#pragma once

#include <new>

#include "imflatbuffers.h"

namespace ImFlatBuffers::detail {

// Runs `body` and turns any exception into a failed R, so no public function
// throws. The details are short enough for the inline storage of std::string:
// reporting that memory ran out must not allocate.
template <typename R, typename Body>
R guarded(Body&& body) noexcept {
  try {
    return body();
  } catch (const std::bad_alloc&) {
    return R::Failure({ImFbErrorCode_Internal, "out of memory"});
  } catch (...) {
    return R::Failure({ImFbErrorCode_Internal, "exception"});
  }
}

}  // namespace ImFlatBuffers::detail
