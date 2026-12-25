# MicroTeX patch: a box marked as multicolumn or multirow may not come from that
# atom (e.g. wrapped in braces), and casting it was invalid.
set(file "${SOURCE}/lib/atom/atom_matrix.cpp")
file(READ "${file}" text)
set(anchor "      // A cell that spans rows is as tall as the rows it covers")
set(guard "      // vellum: la marca solo vale si el átomo es de ese tipo.
      if ((boxarr[i][j]->_type == AtomType::multiColumn && dynamic_cast<const MulticolumnAtom*>(atom.get()) == nullptr) ||
          (boxarr[i][j]->_type == AtomType::multiRow && dynamic_cast<const MultiRowAtom*>(atom.get()) == nullptr)) {
        boxarr[i][j]->_type = AtomType::none;
      }

")
string(FIND "${text}" "// vellum:" done)
if(done EQUAL -1)
  string(FIND "${text}" "${anchor}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "El parche de MicroTeX ya no encaja")
  endif()
  string(REPLACE "${anchor}" "${guard}${anchor}" text "${text}")
  file(WRITE "${file}" "${text}")
endif()

# Second patch: it forces the "en_US.UTF-8" locale, which many systems have not
# generated (and its Windows exception checks a macro clang-cl does not define).
# Formulas that check for digits failed. The classic locale is enough for that.
set(file "${SOURCE}/lib/utils/utils.cpp")
file(READ "${file}" text)
string(FIND "${text}" "std::locale::classic()" done)
if(done EQUAL -1)
  string(FIND "${text}" "static const std::locale locale(\"en_US.UTF-8\");" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "El parche de locale de MicroTeX ya no encaja")
  endif()
  string(REPLACE "static const std::locale locale(\"en_US.UTF-8\");"
                 "static const std::locale& locale = std::locale::classic();" text "${text}")
  file(WRITE "${file}" "${text}")
endif()
