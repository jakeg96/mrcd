#include "CoverThumbs.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Xtc.h>

#include "components/UITheme.h"

bool ensureCoverThumb(RecentBook& book, const int height) {
  if (book.coverBmpPath.empty()) return false;
  if (Storage.exists(UITheme::getCoverThumbPath(book.coverBmpPath, height).c_str())) return true;
  bool success = false;
  if (FsHelpers::hasReflowableBookExtension(book.path)) {
    Epub epub(book.path, "/.crosspoint");
    // Without a book cache there is no cached metadata, so read the cover from the EPUB.
    success = epub.load(false, true) ? epub.generateThumbBmp(height) : epub.generateThumbBmpFromSource(height);
  } else if (FsHelpers::hasXtcExtension(book.path)) {
    Xtc xtc(book.path, "/.crosspoint");
    success = xtc.load() && xtc.generateThumbBmp(height);
  }
  if (!success) {
    RECENT_BOOKS.updateBook(book.path, book.title, book.author, "");
    book.coverBmpPath = "";
  }
  return success;
}
