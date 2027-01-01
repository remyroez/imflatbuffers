#pragma once

#include <imgui.h>

#include "imflatbuffers/document.hpp"
#include "imflatbuffers/error.hpp"

namespace imflatbuffers {

// Draws the field tree of `document` into the current ImGui window and applies
// edits through the Document setters. The caller owns the frame and the window:
// this function never calls NewFrame, Render, Begin, or End. Fails with
// NoImGuiContext when no ImGui context is current.
Result<DrawResult> draw(Document& document);

}  // namespace imflatbuffers
