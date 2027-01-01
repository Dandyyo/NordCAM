# Writes a sum of the sources that the toolpaths come from: cmake -DFILES=a,b -DTO=file.cpp -P tools/kildesum.cmake
# Paths that are saved with a part are used again only by a program with the same sum.
string(REPLACE "," ";" files "${FILES}")
set(all "")
foreach(f ${files})
  file(READ ${f} text)
  string(REPLACE "\r\n" "\n" text "${text}") # the same on Windows
  string(SHA256 one "${text}")
  string(APPEND all ${one})
endforeach()
string(SHA256 sum "${all}")
file(WRITE ${TO} "const char* calculationSum();\nconst char* calculationSum() { return \"${sum}\"; }\n")
