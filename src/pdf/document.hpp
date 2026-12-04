#pragma once
#include <windows.h>
#include <fpdfview.h>
#include <limits>
#include <memory>
#include <stdexcept>
#include <filesystem>
#include <cstdio>

namespace vayu {
struct PasswordRequired : std::runtime_error { PasswordRequired():std::runtime_error("Password required or incorrect.") {} };
struct CloseFile { void operator()(FILE* file) const noexcept { fclose(file); } };
class Document {
    std::unique_ptr<FILE, CloseFile> file_;
    FPDF_FILEACCESS access_{};
    FPDF_DOCUMENT document_{};
    static int read(void* context, unsigned long offset, unsigned char* buffer, unsigned long count) {
        auto file = static_cast<FILE*>(context);
        return _fseeki64(file, offset, SEEK_SET) == 0 && fread(buffer, 1, count, file) == count;
    }
public:
    static FILE* openReadOnly(const std::filesystem::path& path) {
        FILE* file=nullptr;
        return _wfopen_s(&file,path.c_str(),L"rb")==0 ? file : nullptr;
    }
    explicit Document(const std::filesystem::path& path, const char* password = nullptr)
        : Document(openReadOnly(path),password) {}
    Document(FILE* file,const char* password) : file_(file) {
        if (!file_ || _fseeki64(file_.get(), 0, SEEK_END)) throw std::runtime_error("Cannot read file.");
        const auto length = _ftelli64(file_.get());
        if (length <= 0) throw std::runtime_error("Empty or unreadable file.");
        if (length > (std::numeric_limits<unsigned long>::max)())
            throw std::runtime_error("File exceeds the Windows PDFium random-access API limit.");
        access_ = {static_cast<unsigned long>(length), read, file_.get()};
        document_ = FPDF_LoadCustomDocument(&access_, password);
        if (!document_ && FPDF_GetLastError()==FPDF_ERR_PASSWORD) throw PasswordRequired{};
        if (!document_) throw std::runtime_error("PDFium could not open this document.");
    }
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;
    ~Document() { FPDF_CloseDocument(document_); }
    FILE* file() const {return file_.get();}
    FPDF_DOCUMENT get() const { return document_; }
    int pages() const { return FPDF_GetPageCount(document_); }
};
}
