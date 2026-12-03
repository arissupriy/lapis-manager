// SPDX-License-Identifier: MIT

package main

import (
	"context"
	_ "embed"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"syscall"

	"github.com/BurntSushi/toml"
)

//go:embed images.json
var catalogJSON []byte

type image struct {
	Name     string `json:"image"`
	Filename string `json:"filename"`
	Size     int64  `json:"size"`
	SHA256   string `json:"sha256"`
}

type catalog struct {
	System image `json:"system"`
	Vendor image `json:"vendor"`
}

func main() {
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

func run() error {
	uid, err := strconv.ParseUint(os.Getenv("PKEXEC_UID"), 10, 32)
	if os.Geteuid() != 0 || err != nil || uid == 0 {
		return errors.New("Pengimpor memerlukan otorisasi administrator dari Lapis Manager.")
	}
	if len(os.Args) != 3 {
		return errors.New("Pilih satu ZIP system GAPPS dan satu ZIP vendor MAINLINE.")
	}
	if runtime.GOARCH != "amd64" {
		return errors.New("Pasangan image ini mendukung Linux x86_64.")
	}

	ctx, stop := signal.NotifyContext(context.Background(), syscall.SIGINT, syscall.SIGTERM)
	defer stop()
	ctx, cancel := context.WithCancel(ctx)
	defer cancel()
	go func() {
		_, _ = io.Copy(io.Discard, os.Stdin)
		cancel()
	}()

	version, err := exec.CommandContext(ctx, "/usr/bin/lapis", "version").Output()
	if err != nil || strings.TrimSpace(string(version)) != "lapis 0.6.0" {
		return errors.New("Pengimpor ini memerlukan paket LAPIS 0.6.0 untuk IGN.")
	}

	var supported catalog
	if err := json.Unmarshal(catalogJSON, &supported); err != nil {
		return fmt.Errorf("Metadata image tidak dapat dibaca: %w", err)
	}
	workDir := "/var/lib/lapis"
	if err := protectedDir(workDir); err != nil {
		return err
	}
	lock, err := lockImages(workDir)
	if err != nil {
		return err
	}
	defer lock.Close()

	imagesDir := filepath.Join(workDir, "images")
	if err := checkConfig(filepath.Join(workDir, "lapis.toml"), imagesDir); err != nil {
		return err
	}
	if err := protectedDir(imagesDir); err != nil {
		return err
	}
	return installPair(ctx, imagesDir, uint32(uid), os.Stdout, [2]archiveInput{
		{os.Args[1], supported.System},
		{os.Args[2], supported.Vendor},
	}, enableSocket)
}

func protectedDir(path string) error {
	if err := os.Mkdir(path, 0o755); err != nil && !errors.Is(err, os.ErrExist) {
		return err
	}
	info, err := os.Lstat(path)
	if err != nil {
		return err
	}
	if !info.IsDir() || info.Mode().Perm()&0o022 != 0 || info.Sys().(*syscall.Stat_t).Uid != uint32(os.Geteuid()) {
		return fmt.Errorf("Direktori LAPIS tidak memiliki kepemilikan atau izin yang sesuai: %s", path)
	}
	return nil
}

func lockImages(workDir string) (*os.File, error) {
	lock, err := os.OpenFile(filepath.Join(workDir, ".images.lock"), os.O_CREATE|os.O_RDWR|syscall.O_NOFOLLOW|syscall.O_NONBLOCK, 0o644)
	if err != nil {
		return nil, err
	}
	info, err := lock.Stat()
	if err != nil || !info.Mode().IsRegular() || info.Sys().(*syscall.Stat_t).Uid != uint32(os.Geteuid()) {
		lock.Close()
		return nil, errors.New("Berkas lock image LAPIS tidak dapat digunakan.")
	}
	if err := syscall.Flock(int(lock.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); err != nil {
		lock.Close()
		return nil, fmt.Errorf("Image LAPIS sedang digunakan atau gagal dikunci: %w", err)
	}
	return lock, nil
}

func checkConfig(path, imagesDir string) error {
	var config struct {
		Images struct {
			Path       string `toml:"path"`
			Arch       string `toml:"arch"`
			SystemType string `toml:"system_type"`
			VendorType string `toml:"vendor_type"`
		} `toml:"images"`
	}
	_, err := toml.DecodeFile(path, &config)
	if errors.Is(err, os.ErrNotExist) {
		return nil
	}
	if err != nil {
		return fmt.Errorf("Konfigurasi LAPIS tidak dapat dibaca: %w", err)
	}
	images := config.Images
	if images.Path != "" && filepath.Clean(images.Path) != imagesDir {
		return fmt.Errorf("Impor pertama menggunakan direktori standar %s. Konfigurasi saat ini memakai %s.", imagesDir, images.Path)
	}
	if (images.Arch != "" && images.Arch != "x86_64") || (images.VendorType != "" && images.VendorType != "MAINLINE") ||
		(images.SystemType != "" && images.SystemType != "GAPPS") {
		return errors.New("Konfigurasi LAPIS saat ini memakai arsitektur atau varian lain. Pengimpor ini mendukung GAPPS dan MAINLINE x86_64.")
	}
	return nil
}

func enableSocket(ctx context.Context) error {
	if output, err := exec.CommandContext(ctx, "/usr/bin/systemctl", "enable", "--now", "lapis-control.socket").CombinedOutput(); err != nil {
		return fmt.Errorf("Layanan kontrol LAPIS gagal diaktifkan: %w %s", err, strings.TrimSpace(string(output)))
	}
	return nil
}
