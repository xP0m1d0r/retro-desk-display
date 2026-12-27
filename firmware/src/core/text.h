// UTF-8 helpers. No Arduino, no hardware: the same code runs in the tests.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace text {

// Reads one character and moves p behind it. Broken bytes give U+FFFD. At the end it gives 0.
uint32_t nextChar(const char*& p);

// Adds one character. Returns false, and writes nothing, when it does not fit.
bool append(char* out, size_t size, uint32_t character);

bool isValidUtf8(const char* s);
size_t countChars(const char* s);

// Like strlcpy, but it never cuts a character in half.
void copy(char* out, size_t size, const char* in);

// ASCII stand-in for a character the font does not have ("ł" -> "l", "—" -> "-").
// Writes at most 3 characters plus the closing zero.
void fallback(uint32_t character, char out[4]);

}  // namespace text
