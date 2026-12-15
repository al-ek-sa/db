#ifndef CEDAR_BPLUS_TREE_HPP
#define CEDAR_BPLUS_TREE_HPP
#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// In-memory B+Tree used as the ordered index structure for SQL secondary indexes.
// Leaf entries contain duplicate row ids; internal nodes contain separator keys.
class BPlusTree {
    static constexpr std::size_t fanout = 16;
    struct Node {
        bool leaf = true;
        std::vector<std::string> keys;
        std::vector<std::vector<unsigned long long>> values;
        std::vector<std::unique_ptr<Node>> children;
        Node *next = nullptr;
    };
    std::unique_ptr<Node> root_;
    static std::size_t child_for(const Node &n, const std::string &key) {
        return static_cast<std::size_t>(std::upper_bound(n.keys.begin(), n.keys.end(), key) - n.keys.begin());
    }
    struct Split { std::string separator; std::unique_ptr<Node> right; };
    static Split insert_into(Node &node, const std::string &key, unsigned long long rowid) {
        if (node.leaf) {
            auto it = std::lower_bound(node.keys.begin(), node.keys.end(), key);
            auto pos = static_cast<std::size_t>(it - node.keys.begin());
            if (it != node.keys.end() && *it == key) {
                auto &ids = node.values[pos];
                if (std::find(ids.begin(), ids.end(), rowid) == ids.end()) ids.push_back(rowid);
                return {};
            }
            node.keys.insert(it, key);
            node.values.insert(node.values.begin() + static_cast<std::ptrdiff_t>(pos), {rowid});
            if (node.keys.size() <= fanout) return {};
            auto right = std::make_unique<Node>();
            const std::size_t mid = node.keys.size() / 2;
            right->keys.assign(node.keys.begin() + static_cast<std::ptrdiff_t>(mid), node.keys.end());
            right->values.assign(node.values.begin() + static_cast<std::ptrdiff_t>(mid), node.values.end());
            node.keys.erase(node.keys.begin() + static_cast<std::ptrdiff_t>(mid), node.keys.end());
            node.values.erase(node.values.begin() + static_cast<std::ptrdiff_t>(mid), node.values.end());
            right->next = node.next; node.next = right.get();
            return {right->keys.front(), std::move(right)};
        }
        const auto pos = child_for(node, key);
        auto split = insert_into(*node.children[pos], key, rowid);
        if (!split.right) return {};
        node.keys.insert(node.keys.begin() + static_cast<std::ptrdiff_t>(pos), split.separator);
        node.children.insert(node.children.begin() + static_cast<std::ptrdiff_t>(pos + 1), std::move(split.right));
        if (node.children.size() <= fanout + 1) return {};
        const std::size_t mid = node.keys.size() / 2;
        auto right = std::make_unique<Node>(); right->leaf = false;
        std::string separator = node.keys[mid];
        right->keys.assign(node.keys.begin() + static_cast<std::ptrdiff_t>(mid + 1), node.keys.end());
        right->children.insert(right->children.end(), std::make_move_iterator(node.children.begin() + static_cast<std::ptrdiff_t>(mid + 1)), std::make_move_iterator(node.children.end()));
        node.keys.erase(node.keys.begin() + static_cast<std::ptrdiff_t>(mid), node.keys.end());
        node.children.erase(node.children.begin() + static_cast<std::ptrdiff_t>(mid + 1), node.children.end());
        return {std::move(separator), std::move(right)};
    }
    Node *leaf_for(const std::string &key) const {
        Node *n = root_.get();
        while (n && !n->leaf) n = n->children[child_for(*n, key)].get();
        return n;
    }
public:
    BPlusTree() : root_(std::make_unique<Node>()) {}
    void insert(const std::string &key, unsigned long long rowid) {
        auto split = insert_into(*root_, key, rowid);
        if (split.right) {
            auto new_root = std::make_unique<Node>(); new_root->leaf = false;
            new_root->keys.push_back(std::move(split.separator));
            new_root->children.push_back(std::move(root_)); new_root->children.push_back(std::move(split.right));
            root_ = std::move(new_root);
        }
    }
    std::vector<unsigned long long> find(const std::string &key) const {
        Node *n = leaf_for(key); if (!n) return {};
        auto it = std::lower_bound(n->keys.begin(), n->keys.end(), key);
        if (it == n->keys.end() || *it != key) return {};
        return n->values[static_cast<std::size_t>(it - n->keys.begin())];
    }
    void erase(const std::string &key, unsigned long long rowid) {
        Node *n = leaf_for(key); if (!n) return;
        auto it = std::lower_bound(n->keys.begin(), n->keys.end(), key);
        if (it == n->keys.end() || *it != key) return;
        auto pos = static_cast<std::size_t>(it - n->keys.begin()); auto &ids = n->values[pos];
        ids.erase(std::remove(ids.begin(), ids.end(), rowid), ids.end());
        if (ids.empty()) { n->keys.erase(it); n->values.erase(n->values.begin() + static_cast<std::ptrdiff_t>(pos)); }
        // Underflow is intentionally tolerated; separators remain valid because keys are not merged.
    }
};
#endif
