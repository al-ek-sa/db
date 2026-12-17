#include "../src/btree.hpp"
#include <cassert>
#include <iomanip>
#include <sstream>
#include <string>

static std::string key(int n) { std::ostringstream s; s << std::setw(8) << std::setfill('0') << n; return s.str(); }
int main() {
    BPlusTree tree;
    for (unsigned long long i=0;i<5000;i++) tree.insert(key((int)i),i+1);
    tree.insert("duplicate",7); tree.insert("duplicate",9); tree.insert("duplicate",7);
    for (unsigned long long i=0;i<5000;i++) { auto got=tree.find(key((int)i)); assert(got.size()==1 && got[0]==i+1); }
    auto d=tree.find("duplicate"); assert(d.size()==2);
    tree.erase("duplicate",7); d=tree.find("duplicate"); assert(d.size()==1 && d[0]==9);
    tree.erase(key(2500),2501); assert(tree.find(key(2500)).empty());
    tree.insert(key(2500),2501); assert(tree.find(key(2500)).size()==1);
    return 0;
}
