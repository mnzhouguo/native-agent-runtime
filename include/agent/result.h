#pragma once

#include <string>
#include <utility>

namespace agent {

template <typename T>
class Result {
public:
    static Result ok(T value) {
        Result r;
        r.ok_ = true;
        r.value_ = std::move(value);
        return r;
    }

    static Result err(std::string message) {
        Result r;
        r.ok_ = false;
        r.error_ = std::move(message);
        return r;
    }

    [[nodiscard]] bool is_ok() const noexcept {
        return ok_;
    }

    [[nodiscard]] const T& value() const& {
        return value_;
    }

    [[nodiscard]] T& value() & {
        return value_;
    }

    [[nodiscard]] T&& value() && {
        return std::move(value_);
    }

    [[nodiscard]] const std::string& error() const noexcept {
        return error_;
    }

private:
    bool ok_ = false;
    T value_{};
    std::string error_;
};

template <>
class Result<void> {
public:
    static Result ok() {
        Result r;
        r.ok_ = true;
        return r;
    }

    static Result err(std::string message) {
        Result r;
        r.ok_ = false;
        r.error_ = std::move(message);
        return r;
    }

    [[nodiscard]] bool is_ok() const noexcept {
        return ok_;
    }

    [[nodiscard]] const std::string& error() const noexcept {
        return error_;
    }

private:
    bool ok_ = false;
    std::string error_;
};

}  // namespace agent
