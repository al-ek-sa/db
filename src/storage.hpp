#ifndef CEDAR_STORAGE_HPP
#define CEDAR_STORAGE_HPP
#include <array>
#include <cstdint>
#include <cstdio>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <mutex>

namespace cedar_storage {
constexpr std::size_t PAGE_SIZE = 4096;
using Page = std::array<std::uint8_t, PAGE_SIZE>;
using PageId = std::uint32_t;

class PageFile {
    std::FILE *file_ = nullptr;
    std::string path_;
    mutable std::mutex mutex_;
public:
    explicit PageFile(const std::string &path);
    ~PageFile();
    PageFile(const PageFile&) = delete;
    PageFile& operator=(const PageFile&) = delete;
    bool valid() const { return file_ != nullptr; }
    bool read(PageId id, Page &page);
    bool write(PageId id, const Page &page);
    PageId allocate();
    std::uint64_t page_count() const;
    bool sync();
};

class BufferPool {
public:
    struct Frame { PageId id = UINT32_MAX; Page page{}; std::size_t pins = 0; bool dirty = false; std::uint64_t tick = 0; };
private:
    PageFile &file_;
    std::vector<Frame> frames_;
    std::uint64_t clock_ = 0;
    std::mutex mutex_;
    Frame *fetch_unlocked(PageId id);
public:
    explicit BufferPool(PageFile &file, std::size_t capacity = 64);
    Frame *fetch(PageId id);
    void unpin(PageId id, bool dirty = false);
    bool flush(PageId id);
    bool flush_all();
    std::size_t capacity() const { return frames_.size(); }
    std::size_t resident_pages() const;
};

class DiskBPlusTree {
    struct Node { bool leaf = true; PageId id = 0; PageId next = 0; std::vector<std::string> keys; std::vector<std::vector<std::uint64_t>> values; std::vector<PageId> children; };
    PageFile file_;
    BufferPool pool_;
    PageId root_ = 0;
    static constexpr std::size_t MAX_KEYS = 24;
    bool load(PageId id, Node &node);
    bool save(const Node &node);
    bool write_root();
    bool read_root();
    struct Split { bool split = false; std::string separator; PageId right = 0; };
    bool insert_recursive(PageId id, const std::string &key, std::uint64_t rowid, Split &out);
public:
    explicit DiskBPlusTree(const std::string &path, std::size_t buffer_pages = 64);
    bool valid() const;
    bool insert(const std::string &key, std::uint64_t rowid);
    std::vector<std::uint64_t> find(const std::string &key);
    bool sync();
    std::uint64_t page_count() const { return file_.page_count(); }
    std::size_t resident_pages() const { return pool_.resident_pages(); }
};
}
#endif
