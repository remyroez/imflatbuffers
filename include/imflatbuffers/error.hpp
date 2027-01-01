#pragma once

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

namespace imflatbuffers {

enum class ErrorCode {
  Ok = 0,
  EmptyInput,
  InvalidSchema,
  InvalidBuffer,
  IdentifierMismatch,
  UnsupportedType,
  UnknownPath,
  TypeMismatch,
  OutOfRange,
  RequiredField,
  ReadOnly,
  DepthExceeded,
  NoImGuiContext,
  Internal,
};

struct Error {
  ErrorCode code = ErrorCode::Ok;
  std::string detail;
};

// Either a value or an Error. Calling value() on a failure is a contract
// violation: it prints a diagnostic and aborts instead of throwing.
template <typename T>
class Result {
 public:
  static Result success(T value) {
    Result result;
    result.value_.emplace(std::move(value));
    return result;
  }
  static Result failure(Error error) {
    Result result;
    result.error_ = std::move(error);
    return result;
  }

  explicit operator bool() const noexcept { return value_.has_value(); }

  T& value() & {
    require_value();
    return *value_;
  }
  const T& value() const& {
    require_value();
    return *value_;
  }
  T&& value() && {
    require_value();
    return std::move(*value_);
  }

  // ErrorCode::Ok with an empty detail when the result is a success.
  const Error& error() const { return error_; }

 private:
  Result() = default;

  void require_value() const noexcept {
    if (!value_.has_value()) {
      std::fputs("imflatbuffers: Result::value() called on a failure\n", stderr);
      std::abort();
    }
  }

  std::optional<T> value_;
  Error error_;
};

template <>
class Result<void> {
 public:
  static Result success() { return Result(true, Error{}); }
  static Result failure(Error error) { return Result(false, std::move(error)); }

  explicit operator bool() const noexcept { return ok_; }

  // ErrorCode::Ok with an empty detail when the result is a success.
  const Error& error() const { return error_; }

 private:
  Result(bool ok, Error error) : ok_(ok), error_(std::move(error)) {}

  bool ok_;
  Error error_;
};

}  // namespace imflatbuffers
