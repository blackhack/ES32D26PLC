# REQUIRES lists the components that main uses. If you use more, add them here.
# Don't remove it: without it the build fails on Windows, because the command line is too long.
idf_component_register(SRCS "main.cpp"
                       INCLUDE_DIRS "."
                       REQUIRES ES32D26PLC)
