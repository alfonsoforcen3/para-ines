#pragma once

// Only this already-delivered card gets wrapping. Keep its revision, receipts,
// stored frame, navigation and physical tap-to-open behavior intact.
template<class Tag> bool christmasGift(const Tag& tag, bool open) {
  return !open && tag == "\"8e4f6f3f-8167-405e-a98c-a58149877fbf\"";
}
