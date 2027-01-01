# Writes the bytes of INPUT to OUTPUT as a C++ array.
# Usage: cmake -DINPUT=<file> -DOUTPUT=<header> -P embed_bfbs.cmake
file(READ "${INPUT}" hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
file(WRITE "${OUTPUT}"
    "#pragma once\n\n"
    "#include <cstdint>\n\n"
    "inline constexpr std::uint8_t demo_bfbs[] = {${bytes}};\n")
