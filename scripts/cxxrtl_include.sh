#!/bin/sh
# Print the CXXRTL runtime include directory for whichever Yosys is installed:
# a native yosys (yosys-config) or the pip package yowasp-yosys.
if command -v yosys-config >/dev/null 2>&1; then
  echo "$(yosys-config --datdir)/include/backends/cxxrtl/runtime"
else
  python3 -c "import yowasp_yosys, os; print(os.path.join(os.path.dirname(yowasp_yosys.__file__), 'share/include/backends/cxxrtl/runtime'))"
fi
