#include "session.hpp"
#include <glib.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <cmath>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace fs = std::filesystem;
using KeyFile = std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)>;

// A per-photo lock survives atomic replacement of its recipe and is released on process exit.
struct RecipeLock {
    int fd;
    explicit RecipeLock(const fs::path& recipe) {
        if (g_mkdir_with_parents(recipe.parent_path().c_str(), 0700))
            throw std::runtime_error("無法建立本機編輯目錄");
        fd = open((recipe.string()+".lock").c_str(),O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
        if (fd < 0) throw std::runtime_error("無法建立編輯鎖，請檢查本機儲存權限");
        if (flock(fd, LOCK_EX|LOCK_NB)) {
            close(fd);
            throw std::runtime_error("另一個視窗正在編輯相同相片，請先關閉該視窗");
        }
    }
    ~RecipeLock() { close(fd); }
};

Session open_photo(const fs::path& path, const Session* current) {
    if (!fs::is_regular_file(path)) throw std::runtime_error("請選擇本機相片檔案");
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("無法讀取照片，請檢查權限");
    std::unique_ptr<GChecksum, decltype(&g_checksum_free)> hash(
        g_checksum_new(G_CHECKSUM_SHA256), g_checksum_free);
    std::array<guchar, 65536> buffer;
    Session s;
    s.source = path;
    bool first = true;
    while (input.read(reinterpret_cast<char*>(buffer.data()), buffer.size()) || input.gcount()) {
        if (first) s.jpeg = input.gcount() >= 2 && buffer[0] == 255 && buffer[1] == 216;
        first = false;
        g_checksum_update(hash.get(), buffer.data(), input.gcount());
    }
    if (input.bad() || first) throw std::runtime_error("檔案空白或不完整");
    s.recipe = fs::path(g_get_user_data_dir()) / "digital-darkroom" / "edits" /
               (std::string(g_checksum_get_string(hash.get())) + ".ddedit");
    s.lock = current && current->recipe == s.recipe ? current->lock :
             std::make_shared<RecipeLock>(s.recipe);
    s.original = s.jpeg ? dd::load_jpeg(path) : dd::load_raw(path);
    s.small = dd::preview(s.original, 1600);
    if (fs::exists(s.recipe)) {
        KeyFile data(g_key_file_new(), g_key_file_unref);
        if (!g_key_file_load_from_file(data.get(), s.recipe.c_str(), G_KEY_FILE_NONE, nullptr) ||
            g_key_file_get_integer(data.get(), "edit", "version", nullptr) != 1)
            throw std::runtime_error("無法讀取此相片的編輯版本，已保留原有紀錄");
        for (const auto& c : controls) {
            GError* err = nullptr;
            double v = g_key_file_get_double(data.get(), "edit", c.key, &err);
            if (err || !std::isfinite(v) || std::abs(v) > (c.field == &dd::Edits::exposure ? 5 : 100)) {
                g_clear_error(&err);
                throw std::runtime_error("編輯參數異常，已停止載入以保留既有紀錄");
            }
            s.edits.*c.field = float(v);
        }
    }
    return s;
}

bool save_edits(const Session& photo) {
    KeyFile data(g_key_file_new(), g_key_file_unref);
    g_key_file_set_integer(data.get(),"edit","version",1);
    for (const auto& c : controls)
        g_key_file_set_double(data.get(), "edit", c.key, photo.edits.*c.field);
    if (!photo.lock) return false;
    gsize size = 0;
    auto* text = g_key_file_to_data(data.get(), &size, nullptr);
    bool ok = g_file_set_contents_full(photo.recipe.c_str(), text, size,
        GFileSetContentsFlags(G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE),
        0600, nullptr);
    g_free(text);
    return ok;
}
