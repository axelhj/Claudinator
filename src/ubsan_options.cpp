// Apple's UBSan runtime aborts by default. Keep the report and return a failure status.
extern "C" const char* __ubsan_default_options() {
    return "abort_on_error=0:exitcode=1";
}
