# Usage: cmake -DOUT=file.cpp -DTIMELINE=... -DBIGSKY=... -P EmbedJson.cmake
# Emits byte arrays rather than string literals: MSVC limits literal length.
set(body "// Generated from protocol/*.json - do not edit.\n#include \"ProtocolData.h\"\nnamespace sdc::protocol {\n")
foreach(dev TIMELINE BIGSKY)
  string(TOLOWER ${dev} name)
  file(READ "${${dev}}" hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  string(APPEND body "static const unsigned char ${name}Bytes[] = {${bytes}};\nstd::string_view ${name}Json() { return { reinterpret_cast<const char*> (${name}Bytes), sizeof (${name}Bytes) }; }\n")
endforeach()
string(APPEND body "}\n")
file(WRITE "${OUT}" "${body}")
