#pragma once

#include <cstdint>
#include <vector>

#include "codec.hpp"
#include "imflatbuffers.h"
#include "schema_model.hpp"

namespace ImFlatBuffers {
namespace detail {

struct State {
  LoadOptions options;
  std::vector<std::uint8_t> schema;
  SchemaModel model;
  // The bytes of the last load, CreateEmpty, or successful commit.
  std::vector<std::uint8_t> baseline;
  Node root;
  bool dirty = false;
  // An edit that failed in a draw() whose other edits succeeded. That call had
  // to report `edited`, so a later one reports this.
  Result<void> unreported = Result<void>::Success();
};

}  // namespace detail

struct Document::Impl : detail::State {};

namespace detail {

// Lets the editor walk the tree. It still edits through the public setters.
struct DocumentAccess {
  static State& state(Document& document) { return *document.impl_; }
};

}  // namespace detail
}  // namespace ImFlatBuffers
