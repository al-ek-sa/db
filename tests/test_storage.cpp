#include "storage.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>
int main(){
    const std::string path="cedardb_disk_btree_test.pages"; std::remove(path.c_str());
    {
        cedar_storage::DiskBPlusTree tree(path,8); assert(tree.valid());
        for(std::uint64_t i=0;i<1800;i++) assert(tree.insert("key-"+std::to_string(i),i+100));
        for(std::uint64_t i=0;i<1800;i++){auto v=tree.find("key-"+std::to_string(i));assert(v.size()==1&&v[0]==i+100);}
        assert(tree.insert("duplicate",7));assert(tree.insert("duplicate",8));assert(tree.insert("duplicate",7));
        auto d=tree.find("duplicate");assert(d.size()==2);
        assert(tree.sync()); assert(tree.page_count()>10);
    }
    {
        cedar_storage::DiskBPlusTree tree(path,4);assert(tree.valid());
        for(std::uint64_t i=0;i<1800;i++){auto v=tree.find("key-"+std::to_string(i));assert(v.size()==1&&v[0]==i+100);}
        auto d=tree.find("duplicate");assert(d.size()==2);
        assert(tree.sync());
    }
    std::remove(path.c_str());
    std::puts("disk B+Tree and buffer pool tests passed");
}
