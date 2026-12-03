// SPDX-License-Identifier: MIT

package main

import (
	"archive/zip"
	"bytes"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"io"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func fixture(t *testing.T, dir, name, data string) archiveInput {
	t.Helper()
	var content bytes.Buffer
	writer := zip.NewWriter(&content)
	entry, err := writer.Create(name)
	if err != nil {
		t.Fatal(err)
	}
	if _, err := io.WriteString(entry, data); err != nil {
		t.Fatal(err)
	}
	if err := writer.Close(); err != nil {
		t.Fatal(err)
	}
	filename := name + ".zip"
	file := filepath.Join(dir, filename)
	if err := os.WriteFile(file, content.Bytes(), 0o600); err != nil {
		t.Fatal(err)
	}
	hash := sha256.Sum256(content.Bytes())
	return archiveInput{file, image{name, filename, int64(content.Len()), hex.EncodeToString(hash[:])}}
}

func TestInstallPair(t *testing.T) {
	inputDir := t.TempDir()
	inputs := [2]archiveInput{
		fixture(t, inputDir, "system.img", "system bytes"),
		fixture(t, inputDir, "vendor.img", "vendor bytes"),
	}
	uid := uint32(os.Geteuid())

	t.Run("publishes both and retains unfinished downloads", func(t *testing.T) {
		dir := t.TempDir()
		part := filepath.Join(dir, "system.zip.part")
		if err := os.WriteFile(part, []byte("partial"), 0o600); err != nil {
			t.Fatal(err)
		}
		prepare := func(context.Context) error {
			for _, input := range inputs {
				if _, err := os.Stat(filepath.Join(dir, input.Image.Name)); !errors.Is(err, os.ErrNotExist) {
					t.Fatalf("found a published image before commit: %v", err)
				}
			}
			return nil
		}
		if err := installPair(context.Background(), dir, uid, io.Discard, inputs, prepare); err != nil {
			t.Fatal(err)
		}
		for name, expected := range map[string]string{"system.img": "system bytes", "vendor.img": "vendor bytes", "system.zip.part": "partial"} {
			data, err := os.ReadFile(filepath.Join(dir, name))
			if err != nil || string(data) != expected {
				t.Fatalf("%s: got %q, %v", name, data, err)
			}
		}
		if err := installPair(context.Background(), dir, uid, io.Discard, inputs, prepare); err == nil {
			t.Fatal("a second import must not overwrite the installed images")
		}
	})

	t.Run("bad hash leaves no image or staging files", func(t *testing.T) {
		dir := t.TempDir()
		invalid := inputs
		invalid[1].Image.SHA256 = strings.Repeat("0", 64)
		err := installPair(context.Background(), dir, uid, io.Discard, invalid, func(context.Context) error {
			t.Fatal("invalid archive reached the activation step")
			return nil
		})
		if err == nil || !strings.Contains(err.Error(), "SHA-256") {
			t.Fatalf("wanted checksum rejection, got %v", err)
		}
		entries, err := os.ReadDir(dir)
		if err != nil || len(entries) != 0 {
			t.Fatalf("import left files behind: %v, %v", entries, err)
		}
	})

	t.Run("cancellation before publishing leaves no image", func(t *testing.T) {
		dir := t.TempDir()
		ctx, cancel := context.WithCancel(context.Background())
		defer cancel()
		err := installPair(ctx, dir, uid, io.Discard, inputs, func(context.Context) error {
			cancel()
			return nil
		})
		if !errors.Is(err, context.Canceled) {
			t.Fatalf("wanted cancellation, got %v", err)
		}
		entries, err := os.ReadDir(dir)
		if err != nil || len(entries) != 0 {
			t.Fatalf("cancellation left files behind: %v, %v", entries, err)
		}
	})

	t.Run("interrupted publish preserves unrelated files", func(t *testing.T) {
		dir := t.TempDir()
		stage := filepath.Join(dir, stagingDirectory)
		if err := os.Mkdir(stage, 0o700); err != nil {
			t.Fatal(err)
		}
		staged := filepath.Join(stage, "system.img")
		if err := os.WriteFile(staged, []byte("interrupted image"), 0o644); err != nil {
			t.Fatal(err)
		}
		if err := os.Link(staged, filepath.Join(dir, "system.img")); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(filepath.Join(dir, "vendor.img"), []byte("existing image"), 0o644); err != nil {
			t.Fatal(err)
		}
		if err := recoverStage(dir, stage, [2]string{"system.img", "vendor.img"}); err != nil {
			t.Fatal(err)
		}
		entries, err := os.ReadDir(dir)
		if err != nil || len(entries) != 1 || entries[0].Name() != "vendor.img" {
			t.Fatalf("expected just the existing vendor image, got %v, %v", entries, err)
		}
	})

	t.Run("recovers a previous version's interrupted import", func(t *testing.T) {
		dir := t.TempDir()
		legacyStage := filepath.Join(dir, previousStagingDirectory)
		if err := os.Mkdir(legacyStage, 0o700); err != nil {
			t.Fatal(err)
		}
		staged := filepath.Join(legacyStage, "system.img")
		if err := os.WriteFile(staged, []byte("interrupted image"), 0o644); err != nil {
			t.Fatal(err)
		}
		if err := os.Link(staged, filepath.Join(dir, "system.img")); err != nil {
			t.Fatal(err)
		}
		if err := installPair(context.Background(), dir, uid, io.Discard, inputs, func(context.Context) error { return nil }); err != nil {
			t.Fatal(err)
		}
		data, err := os.ReadFile(filepath.Join(dir, "system.img"))
		if err != nil || string(data) != "system bytes" {
			t.Fatalf("expected the new system image, got %q, %v", data, err)
		}
		if _, err := os.Lstat(legacyStage); !errors.Is(err, os.ErrNotExist) {
			t.Fatalf("old staging directory was left behind: %v", err)
		}
	})
}

func TestImageLockBlocksAnotherImport(t *testing.T) {
	dir := t.TempDir()
	lock, err := lockImages(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer lock.Close()
	other, err := lockImages(dir)
	if err == nil {
		other.Close()
		t.Fatal("a second import acquired the existing lock")
	}
}
