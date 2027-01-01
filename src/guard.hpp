#pragma once

#include <new>

#include "imflatbuffers/error.hpp"

namespace imflatbuffers::detail {

// Runs `body` and turns any exception into a failed R, so no public function
// throws. The details are short enough for the inline storage of std::string:
// reporting that memory ran out must not allocate.
template <typename R, typename Body>
R guarded(Body&& body) noexcept {
  try {
    return body();
  } catch (const std::bad_alloc&) {
    return R::failure({ErrorCode::Internal, "out of memory"});
  } catch (...) {
    return R::failure({ErrorCode::Internal, "exception"});
  }
}

}  // namespace imflatbuffers::detail
