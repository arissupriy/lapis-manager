// SPDX-License-Identifier: MIT

package main

import (
	"archive/zip"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"os"
	"path"
	"path/filepath"
	"syscall"
)

type archiveInput struct {
	Path  string
	Image image
}

const stagingDirectory = ".lapis-manager-import"
const previousStagingDirectory = ".lapis-tools-import"

func installPair(ctx context.Context, dir string, uid uint32, progress io.Writer, inputs [2]archiveInput, prepare func(context.Context) error) (err error) {
	stage := filepath.Join(dir, stagingDirectory)
	names := [2]string{inputs[0].Image.Name, inputs[1].Image.Name}
	for _, pending := range []string{filepath.Join(dir, previousStagingDirectory), stage} {
		if err := recoverStage(dir, pending, names); err != nil {
			return fmt.Errorf("Impor sebelumnya tidak dapat dipulihkan: %w", err)
		}
	}
	for _, name := range names {
		if _, err := os.Lstat(filepath.Join(dir, name)); err == nil {
			return fmt.Errorf("%s sudah ada. Impor ini hanya untuk pemasangan pertama.", name)
		} else if !errors.Is(err, os.ErrNotExist) {
			return err
		}
	}
	if err := ctx.Err(); err != nil {
		return err
	}
	if err := os.Mkdir(stage, 0o700); err != nil {
		return err
	}
	defer func() { err = errors.Join(err, recoverStage(dir, stage, names)) }()

	for _, input := range inputs {
		if err := stageImage(ctx, stage, uid, progress, input); err != nil {
			return err
		}
	}
	if err := syncDir(stage); err != nil {
		return err
	}
	if err := syncDir(dir); err != nil {
		return err
	}
	if err := prepare(ctx); err != nil {
		return err
	}
	if err := ctx.Err(); err != nil {
		return err
	}

	fmt.Fprintln(progress, "Memasang pasangan image Android…")
	for _, name := range names {
		if err := os.Link(filepath.Join(stage, name), filepath.Join(dir, name)); err != nil {
			return fmt.Errorf("Gagal memasang %s: %w", name, err)
		}
	}
	return syncDir(dir)
}

// If an import stopped after linking one image, recover only that link.
// An existing image can be unrelated and must survive recovery.
func recoverStage(dir, stage string, names [2]string) error {
	info, err := os.Lstat(stage)
	if errors.Is(err, os.ErrNotExist) {
		return nil
	}
	if err != nil {
		return err
	}
	if !info.IsDir() || info.Mode().Perm() != 0o700 || info.Sys().(*syscall.Stat_t).Uid != uint32(os.Geteuid()) {
		return fmt.Errorf("Direktori sementara tidak dapat digunakan: %s", stage)
	}
	var linked []string
	for _, name := range names {
		target := filepath.Join(dir, name)
		old, err := os.Lstat(target)
		if errors.Is(err, os.ErrNotExist) {
			continue
		}
		if err != nil {
			return err
		}
		staged, err := os.Lstat(filepath.Join(stage, name))
		if err == nil && os.SameFile(old, staged) {
			linked = append(linked, target)
		} else if err != nil && !errors.Is(err, os.ErrNotExist) {
			return err
		}
	}
	if len(linked) == 1 {
		if err := os.Remove(linked[0]); err != nil {
			return err
		}
	}
	if err := os.RemoveAll(stage); err != nil {
		return err
	}
	return syncDir(dir)
}

func stageImage(ctx context.Context, stage string, uid uint32, progress io.Writer, input archiveInput) error {
	fmt.Fprintf(progress, "Memverifikasi %s…\n", input.Image.Name)
	archive, err := verifyArchive(ctx, stage, uid, input)
	if err != nil {
		return fmt.Errorf("%s: %w", input.Image.Name, err)
	}
	defer os.Remove(archive.Name())
	defer archive.Close()

	zr, err := zip.NewReader(archive, input.Image.Size)
	if err != nil {
		return err
	}
	var member *zip.File
	for _, entry := range zr.File {
		if path.Base(entry.Name) == input.Image.Name && entry.Mode().IsRegular() {
			if member != nil {
				return fmt.Errorf("ZIP memiliki lebih dari satu %s.", input.Image.Name)
			}
			member = entry
		}
	}
	if member == nil || member.UncompressedSize64 == 0 {
		return fmt.Errorf("ZIP tidak berisi %s yang dapat dipasang.", input.Image.Name)
	}
	if err := checkSpace(stage, member.UncompressedSize64); err != nil {
		return err
	}

	fmt.Fprintf(progress, "Mengekstrak %s…\n", input.Image.Name)
	reader, err := member.Open()
	if err != nil {
		return err
	}
	defer reader.Close()
	output, err := os.OpenFile(filepath.Join(stage, input.Image.Name), os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0o644)
	if err != nil {
		return err
	}
	_, copyErr := io.Copy(output, cancelReader{ctx, reader})
	return errors.Join(copyErr, output.Sync(), output.Close())
}

// Keep a private copy so the bytes extracted are exactly the bytes verified.
func verifyArchive(ctx context.Context, stage string, uid uint32, input archiveInput) (*os.File, error) {
	// Linux O_PATH obtains a descriptor without opening a device or FIFO for I/O.
	const openPath = 0x200000
	fd, err := syscall.Open(input.Path, openPath|syscall.O_NOFOLLOW|syscall.O_CLOEXEC, 0)
	if err != nil {
		return nil, err
	}
	ref := os.NewFile(uintptr(fd), input.Path)
	defer ref.Close()
	info, err := ref.Stat()
	if err != nil {
		return nil, err
	}
	if !info.Mode().IsRegular() || info.Sys().(*syscall.Stat_t).Uid != uid {
		return nil, errors.New("Pilih ZIP biasa yang dimiliki akun desktop Anda.")
	}
	if info.Size() != input.Image.Size {
		return nil, fmt.Errorf("ukuran ZIP tidak sesuai. Gunakan %s (%d byte).", input.Image.Filename, input.Image.Size)
	}
	if err := checkSpace(stage, uint64(input.Image.Size)); err != nil {
		return nil, err
	}
	f, err := os.Open(fmt.Sprintf("/proc/self/fd/%d", ref.Fd()))
	if err != nil {
		return nil, err
	}
	defer f.Close()
	archive, err := os.CreateTemp(stage, "archive-*.zip")
	if err != nil {
		return nil, err
	}
	hash := sha256.New()
	count, err := io.Copy(io.MultiWriter(archive, hash), io.LimitReader(cancelReader{ctx, f}, input.Image.Size+1))
	if err == nil && (count != input.Image.Size || hex.EncodeToString(hash.Sum(nil)) != input.Image.SHA256) {
		err = fmt.Errorf("SHA-256 tidak cocok. Gunakan ZIP lengkap %s dari tautan resmi.", input.Image.Filename)
	}
	if err != nil {
		archive.Close()
		return nil, err
	}
	return archive, nil
}

func checkSpace(dir string, bytes uint64) error {
	var fs syscall.Statfs_t
	if err := syscall.Statfs(dir, &fs); err != nil {
		return err
	}
	if fs.Bavail*uint64(fs.Bsize) < bytes {
		return fmt.Errorf("Ruang disk tidak cukup untuk impor. Tahap ini memerlukan %d MiB.", (bytes+(1<<20)-1)>>20)
	}
	return nil
}

func syncDir(path string) error {
	dir, err := os.Open(path)
	if err != nil {
		return err
	}
	defer dir.Close()
	return dir.Sync()
}

type cancelReader struct {
	ctx context.Context
	in  io.Reader
}

func (r cancelReader) Read(p []byte) (int, error) {
	if err := r.ctx.Err(); err != nil {
		return 0, err
	}
	return r.in.Read(p)
}
