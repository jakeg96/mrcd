#pragma once

#include "RecentBooksStore.h"

// Makes sure the cover thumbnail of `book` exists at `height`, generating it
// from the book when missing. Returns false when the book has no cover; then
// the recent-books entry forgets its cover path.
bool ensureCoverThumb(RecentBook& book, int height);
