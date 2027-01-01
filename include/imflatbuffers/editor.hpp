#pragma once

#include <imgui.h>

#include "imflatbuffers/document.hpp"
#include "imflatbuffers/error.hpp"

namespace imflatbuffers {

// Draws the field tree of `document` into the current ImGui window and applies
// edits through the Document setters. The caller owns the frame and the window:
// this function never calls NewFrame, Render, Begin, or End. Fails with
// NoImGuiContext when no ImGui context is current.
//
// A failed edit leaves the document as it was and is returned as the error. If
// another edit succeeded in the same call, that call returns edited = true and
// the error comes from the next call that applies no edit.
Result<DrawResult> draw(Document& document);

}  // namespace imflatbuffers
