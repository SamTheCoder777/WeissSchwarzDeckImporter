#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QString>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

class TcgUtil {
  public:
#ifdef _WIN32
    static std::wstring utf8_to_wide(const std::string &s) {
        if (s.empty())
            return {};
        int n =
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
        if (!n)
            throw std::runtime_error("Invalid UTF-8 path");
        std::wstring w(n, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), w.data(), n);
        return w;
    }
#endif
    static QString qs(const std::string &s) { return QString::fromUtf8(s.data(), int(s.size())); }
    static std::filesystem::path path(const std::string &s) { return std::filesystem::u8path(s); }
    static std::string utf8(const std::filesystem::path &p) {
        const auto s = p.u8string();
        return {reinterpret_cast<const char *>(s.data()), s.size()};
    }
    using BinaryFile = std::unique_ptr<FILE, int (*)(FILE *)>;
    static BinaryFile open_binary(const std::string &name, bool writing = false) {
#ifdef _WIN32
        FILE *f = _wfopen(utf8_to_wide(name).c_str(), writing ? L"wb" : L"rb");
#else
        FILE *f = std::fopen(name.c_str(), writing ? "wb" : "rb");
#endif
        if (!f)
            throw std::runtime_error("Cannot open " + name);
        return BinaryFile(f, &std::fclose);
    }
    static QJsonDocument json(const std::string &name) {
        QFile f(qs(name));
        if (!f.open(QIODevice::ReadOnly))
            throw std::runtime_error("Cannot open " + name);
        QJsonParseError error;
        auto d = QJsonDocument::fromJson(f.readAll(), &error);
        if (error.error != QJsonParseError::NoError)
            throw std::runtime_error("Invalid JSON: " + name);
        return d;
    }
    static void write_json(const std::string &name, const QJsonDocument &d) {
        QSaveFile f(qs(name));
        const auto bytes = d.toJson(QJsonDocument::Indented);
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
            throw std::runtime_error("Cannot write " + name);
    }
    static std::string sha256(const std::string &name) {
        QFile f(qs(name));
        if (!f.open(QIODevice::ReadOnly))
            throw std::runtime_error("Cannot hash " + name);
        QCryptographicHash h(QCryptographicHash::Sha256);
        if (!h.addData(&f))
            throw std::runtime_error("Cannot hash " + name);
        return h.result().toHex().toStdString();
    }
    static std::vector<std::string> read_json_string_array(const std::string &name) {
        auto d = json(name);
        if (!d.isArray())
            throw std::runtime_error("Expected JSON array: " + name);
        std::vector<std::string> out;
        for (const auto &v : d.array()) {
            if (!v.isString())
                throw std::runtime_error("Expected string ID: " + name);
            out.push_back(v.toString().toUtf8().toStdString());
        }
        return out;
    }
    static void write_json_string_array(const std::string &name,
                                        const std::vector<std::string> &data) {
        QJsonArray a;
        for (const auto &s : data)
            a.append(qs(s));
        write_json(name, QJsonDocument(a));
    }
    static std::vector<int> read_npy_int(const std::string &name) {
        std::ifstream f(path(name), std::ios::binary);
        if (!f)
            throw std::runtime_error("Cannot open " + name);
        char magic[6];
        f.read(magic, 6);
        unsigned char version[2];
        f.read(reinterpret_cast<char *>(version), 2);
        if (!f || std::memcmp(magic, "\x93NUMPY", 6) != 0 || version[0] < 1 || version[0] > 3)
            throw std::runtime_error("Invalid NPY: " + name);
        auto le = [&](int n) {
            uint32_t v = 0;
            for (int i = 0; i < n; ++i) {
                int b = f.get();
                if (b < 0)
                    throw std::runtime_error("Truncated NPY");
                v |= uint32_t(b) << (i * 8);
            }
            return v;
        };
        uint32_t size = le(version[0] == 1 ? 2 : 4);
        if (size > 1024 * 1024)
            throw std::runtime_error("Invalid NPY header size");
        std::string header(size, '\0');
        f.read(header.data(), size);
        bool i64 = header.find("'<i8'") != std::string::npos;
        bool i32 = header.find("'<i4'") != std::string::npos;
        if (!f || (!i64 && !i32) || header.find("False") == std::string::npos)
            throw std::runtime_error("Need little-endian int32/int64 C-order row2card.npy");

        auto sp = header.find("'shape'");
        auto lp = header.find('(', sp), rp = header.find(')', lp);
        if (sp == std::string::npos || lp == std::string::npos || rp == std::string::npos)
            throw std::runtime_error("Invalid NPY shape");
        const auto dims = header.substr(lp + 1, rp - lp - 1);
        size_t comma = dims.find(',');
        if (comma == std::string::npos ||
            dims.find_first_not_of(" \t", comma + 1) != std::string::npos)
            throw std::runtime_error("row2card.npy must have shape (N,)");
        size_t count = std::stoull(dims.substr(0, comma));
        const auto start = f.tellg();
        f.seekg(0, std::ios::end);
        const auto bytes = f.tellg() - start;
        f.seekg(start);
        if (bytes < 0 || uint64_t(bytes) != uint64_t(count) * (i64 ? 8 : 4))
            throw std::runtime_error("NPY length mismatch");
        std::vector<int> result;
        result.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            uint64_t v = le(4);
            if (i64)
                v |= uint64_t(le(4)) << 32;
            if (v > uint64_t(std::numeric_limits<int>::max()))
                throw std::runtime_error("Invalid/overflowing card slot");
            result.push_back(int(v));
        }
        return result;
    }
    static void write_npy_int(const std::string &name, const std::vector<int> &values) {
        std::ofstream f(path(name), std::ios::binary);
        if (!f)
            throw std::runtime_error("Cannot write " + name);
        std::string h = "{'descr': '<i4', 'fortran_order': False, 'shape': (" +
                        std::to_string(values.size()) + ",), }";
        h.append((16 - (10 + h.size() + 1) % 16) % 16, ' ');
        h += '\n';
        f.write("\x93NUMPY\x01\x00", 8);
        uint16_t n = uint16_t(h.size());
        f.put(char(n & 255));
        f.put(char(n >> 8));
        f.write(h.data(), h.size());
        for (int value : values) {
            if (value < 0)
                throw std::runtime_error("Negative card slot");
            uint32_t v = uint32_t(value);
            for (int j = 0; j < 4; ++j)
                f.put(char((v >> (8 * j)) & 255));
        }
        if (!f)
            throw std::runtime_error("Failed writing " + name);
    }
};
