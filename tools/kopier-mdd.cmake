# Copies the machine definitions that are not there yet: cmake -DFROM=mdd -DTO=folder -P tools/kopier-mdd.cmake
file(GLOB files ${FROM}/*.mdd)
foreach(f ${files})
  get_filename_component(name ${f} NAME)
  if(NOT EXISTS ${TO}/${name})
    file(COPY ${f} DESTINATION ${TO})
  endif()
endforeach()
