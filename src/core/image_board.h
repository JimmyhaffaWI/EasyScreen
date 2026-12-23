// image_board.h - which board an update image was built for, read while it uploads (diag.h, the /update page).
// Every image with a built-in GitHub updater holds its own update folder as text ("/EasyScreen/<branch>/<board>/dist/",
// net_update.h). Looks of one board share its family ("cyd", "cyd_scope"); another family's image would start on the
// wrong screen and pins. An image that names no folder (cyd_vortex has no GitHub updater) is not judged.
// Plain C++ with no Arduino types: tested by test/host_test.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct ImageBoard {
  char board[24] = "";                       // the board the image names, "" none yet

  void feed(const uint8_t* d, size_t n) { for (size_t i = 0; i < n && !board[0]; i++) step((char)d[i]); }
  // The image names a board of another family than mine.
  bool foreign(const char* mine) const {
    const size_t a = family(board), b = family(mine);
    return board[0] && (a != b || strncmp(board, mine, a) != 0);
  }

 private:
  char path_[48];
  uint8_t at_ = 0, len_ = 0;
  static size_t family(const char* s) { return strcspn(s, "_"); }
  void step(char c) {
    static const char KEY[] = "/EasyScreen/";
    if (at_ < sizeof KEY - 1) {              // looking for the key ('/' is only its first and last character)
      at_ = c == KEY[at_] ? (uint8_t)(at_ + 1) : c == '/' ? 1 : 0;
      len_ = 0;
      return;
    }
    if (c < 0x21 || c > 0x7E || len_ >= sizeof path_ - 1) { at_ = 0; return; }   // not a folder after all
    path_[len_++] = c; path_[len_] = 0;
    if (len_ < 6 || strcmp(path_ + len_ - 6, "/dist/")) return;
    at_ = 0; path_[len_ - 6] = 0;
    const char* b = strrchr(path_, '/');
    if (b && b[1] && strlen(b + 1) < sizeof board) strcpy(board, b + 1);
  }
};
