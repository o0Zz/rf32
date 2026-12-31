#pragma once

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

namespace rf32 {

// Appends to a fixed buffer, keeps it terminated, counts what was written. No heap, no %f
// (avr-libc's printf prints "?" for floats).
class JsonWriter {
public:
    JsonWriter(char *out, size_t size) : out_(out), size_(size) {
        if (size_ > 0) {
            out_[0] = '\0';
        }
    }

    void add(const char *format, ...) {
        if (used_ + 1 >= size_) {
            return;
        }
        va_list args;
        va_start(args, format);
        const int n = vsnprintf(out_ + used_, size_ - used_, format, args);
        va_end(args);
        if (n > 0) {
            used_ += static_cast<size_t>(n);
            if (used_ >= size_) {
                used_ = size_ - 1;
            }
        }
    }

    // ,"name":value with one decimal (or none). name nullptr: the value alone.
    void addNumber(const char *name, float value, bool oneDecimal) {
        const float scaled = oneDecimal ? value * 10.0f : value;
        long rounded = static_cast<long>(scaled < 0 ? scaled - 0.5f : scaled + 0.5f);
        const char *sign = "";
        if (rounded < 0) {
            sign = "-";
            rounded = -rounded;
        }
        if (name) {
            add(",\"%s\":", name);
        }
        if (oneDecimal) {
            add("%s%ld.%ld", sign, rounded / 10, rounded % 10);
        } else {
            add("%s%ld", sign, rounded);
        }
    }

    // Text as a JSON string body (quotes, backslashes and control characters escaped), no quotes around.
    void addEscaped(const char *text) {
        for (const char *c = text; c && *c; ++c) {
            const unsigned char u = static_cast<unsigned char>(*c);
            if (u == '"' || u == '\\') {
                add("\\%c", u);
            } else if (u < 0x20) {
                add("\\u%04x", u);
            } else {
                add("%c", u);
            }
        }
    }

    size_t length() const { return used_; }
    bool full() const { return used_ + 1 >= size_; }

private:
    char *out_;
    size_t size_;
    size_t used_{0};
};

}  // namespace rf32
