from pathlib import Path

Import("env")

# LVGL is compiled as a separate library. Give it the same configuration as
# the app, including the vendor header used by the local lv_conf.h wrapper.
vendor = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env.subst("$PIOENV") / "TTGO TWatch Library" / "src"
env.Prepend(CPPPATH=[env.subst("$PROJECT_INCLUDE_DIR"), str(vendor)])
