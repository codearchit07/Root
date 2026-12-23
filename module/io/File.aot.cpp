// Native implementation of File (module/io/File.gs) for AOT builds — plain C++, no G# types.
// The functions match the declarations gsc generates in <program>.native.h; gsc lists this file as a source to compile.
#include <cstdint>
#include <cstdio>
#include <string>

namespace {
FILE* fileOf(int64_t h) { return (FILE*)(intptr_t)h; }
}

namespace native {
int64_t File_NativeOpen(const std::string& path, const std::string& mode) {
    FILE* f = fopen(path.c_str(), mode.c_str());
    return f ? (int64_t)(intptr_t)f : 0;
}
void File_NativeClose(int64_t handle) { if (FILE* f = fileOf(handle)) fclose(f); }
int32_t File_NativeReadByte(int64_t handle) {
    FILE* f = fileOf(handle);
    int c = f ? fgetc(f) : -1;
    return c == EOF ? -1 : c;
}
void File_NativeWriteByte(int64_t handle, int32_t b) { if (FILE* f = fileOf(handle)) fputc(b, f); }
std::string File_NativeReadLine(int64_t handle) {
    std::string line;
    if (FILE* f = fileOf(handle)) { int c; while ((c = fgetc(f)) != EOF && c != '\n') line += (char)c; }
    return line;
}
std::string File_NativeReadAll(int64_t handle) {
    std::string out;
    if (FILE* f = fileOf(handle)) { char buf[4096]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n); }
    return out;
}
void File_NativeWriteString(int64_t handle, const std::string& s) { if (FILE* f = fileOf(handle)) fwrite(s.data(), 1, s.size(), f); }
bool File_NativeEof(int64_t handle) { FILE* f = fileOf(handle); return !f || feof(f) != 0; }
bool File_NativeExists(const std::string& path) {
    FILE* f = fopen(path.c_str(), "r");
    if (f) fclose(f);
    return f != nullptr;
}
}
