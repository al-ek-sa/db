#include "storage.hpp"
#include <algorithm>
#include <cstring>
#include <limits>

namespace cedar_storage {
namespace {
constexpr std::uint32_t FILE_MAGIC = 0x43445047U; // CDPG
constexpr std::uint32_t NODE_MAGIC = 0x43444254U; // CDBT
void put32(Page &p, std::size_t &o, std::uint32_t v) { for (int i=0;i<4;i++) p[o++]=static_cast<std::uint8_t>(v>>(i*8)); }
std::uint32_t get32(const Page &p, std::size_t &o) { std::uint32_t v=0; for(int i=0;i<4;i++) v|=static_cast<std::uint32_t>(p[o++])<<(i*8); return v; }
void put64(Page &p, std::size_t &o, std::uint64_t v) { for(int i=0;i<8;i++) p[o++]=static_cast<std::uint8_t>(v>>(i*8)); }
std::uint64_t get64(const Page &p, std::size_t &o) { std::uint64_t v=0; for(int i=0;i<8;i++) v|=static_cast<std::uint64_t>(p[o++])<<(i*8); return v; }
}
PageFile::PageFile(const std::string &path): path_(path) {
    file_=std::fopen(path.c_str(), "r+b");
    if (!file_) file_=std::fopen(path.c_str(), "w+b");
    if (!file_) return;
    if (page_count()==0) { Page p{}; std::size_t o=0; put32(p,o,FILE_MAGIC); put32(p,o,1); write(0,p); sync(); }
}
PageFile::~PageFile(){ if(file_) std::fclose(file_); }
bool PageFile::read(PageId id, Page &page) { std::lock_guard<std::mutex> g(mutex_); if(!file_) return false; if(std::fseek(file_, static_cast<long>(static_cast<std::uint64_t>(id)*PAGE_SIZE), SEEK_SET)!=0) return false; return std::fread(page.data(),1,PAGE_SIZE,file_)==PAGE_SIZE; }
bool PageFile::write(PageId id,const Page &page){ std::lock_guard<std::mutex> g(mutex_); if(!file_) return false; if(std::fseek(file_,static_cast<long>(static_cast<std::uint64_t>(id)*PAGE_SIZE),SEEK_SET)!=0) return false; return std::fwrite(page.data(),1,PAGE_SIZE,file_)==PAGE_SIZE; }
PageId PageFile::allocate(){ std::lock_guard<std::mutex> g(mutex_); if(!file_) return 0; if(std::fseek(file_,0,SEEK_END)!=0) return 0; long n=std::ftell(file_); if(n<0 || static_cast<std::uint64_t>(n)%PAGE_SIZE) return 0; PageId id=static_cast<PageId>(static_cast<std::uint64_t>(n)/PAGE_SIZE); Page p{}; if(std::fwrite(p.data(),1,PAGE_SIZE,file_)!=PAGE_SIZE) return 0; return id; }
std::uint64_t PageFile::page_count() const { std::lock_guard<std::mutex> g(mutex_); if(!file_ || std::fseek(file_,0,SEEK_END)!=0) return 0; long n=std::ftell(file_); return n<0?0:static_cast<std::uint64_t>(n)/PAGE_SIZE; }
bool PageFile::sync(){ std::lock_guard<std::mutex> g(mutex_); return file_ && std::fflush(file_)==0; }
BufferPool::BufferPool(PageFile &f,std::size_t c):file_(f),frames_(std::max<std::size_t>(1,c)){}
BufferPool::Frame *BufferPool::fetch_unlocked(PageId id){
    for(auto &f:frames_) if(f.id==id){ f.pins++; f.tick=++clock_; return &f; }
    Frame *victim=nullptr; for(auto &f:frames_) if(f.pins==0 && (!victim || f.id==UINT32_MAX || (victim->id!=UINT32_MAX && f.tick<victim->tick))) victim=&f;
    if(!victim) return nullptr;
    if(victim->id!=UINT32_MAX && victim->dirty && !file_.write(victim->id,victim->page)) return nullptr;
    if(!file_.read(id,victim->page)) return nullptr;
    victim->id=id; victim->pins=1; victim->dirty=false; victim->tick=++clock_; return victim;
}
BufferPool::Frame *BufferPool::fetch(PageId id){std::lock_guard<std::mutex> g(mutex_); return fetch_unlocked(id);}
void BufferPool::unpin(PageId id,bool dirty){std::lock_guard<std::mutex> g(mutex_); for(auto &f:frames_) if(f.id==id){if(f.pins) --f.pins; f.dirty=f.dirty||dirty; f.tick=++clock_; return;}}
bool BufferPool::flush(PageId id){std::lock_guard<std::mutex> g(mutex_); for(auto &f:frames_) if(f.id==id) { if(f.pins) return false; if(f.dirty && !file_.write(id,f.page)) return false; f.dirty=false; return true;} return true;}
bool BufferPool::flush_all(){std::lock_guard<std::mutex> g(mutex_); for(auto &f:frames_) if(f.id!=UINT32_MAX && f.dirty){if(f.pins || !file_.write(f.id,f.page)) return false; f.dirty=false;} return file_.sync();}
std::size_t BufferPool::resident_pages() const {std::size_t n=0; for(const auto &f:frames_) if(f.id!=UINT32_MAX) ++n; return n;}

DiskBPlusTree::DiskBPlusTree(const std::string &path,std::size_t pages):file_(path),pool_(file_,pages){ if(file_.valid()) { if(!read_root()){ root_=file_.allocate(); if(root_ && write_root()){Node n; n.id=root_; save(n); }} } }
bool DiskBPlusTree::valid() const { return file_.valid() && root_!=0; }
bool DiskBPlusTree::load(PageId id,Node &n){auto *f=pool_.fetch(id); if(!f)return false; const Page p=f->page; pool_.unpin(id); std::size_t o=0; if(get32(p,o)!=NODE_MAGIC)return false; n.id=id; n.leaf=p[o++]!=0; n.next=get32(p,o); auto count=get32(p,o); if(count>MAX_KEYS+1)return false; n.keys.clear();n.values.clear();n.children.clear(); for(std::uint32_t i=0;i<count;i++){auto len=get32(p,o); if(len>256 || o+len+4>PAGE_SIZE)return false; n.keys.emplace_back(reinterpret_cast<const char*>(p.data()+o),len);o+=len; if(n.leaf){auto c=get32(p,o);if(c>(PAGE_SIZE-o)/8)return false;std::vector<std::uint64_t> ids;for(std::uint32_t j=0;j<c;j++)ids.push_back(get64(p,o));n.values.push_back(std::move(ids));}else n.children.push_back(get32(p,o));} if(!n.leaf)n.children.push_back(get32(p,o)); return true;}
bool DiskBPlusTree::save(const Node &n){auto *f=pool_.fetch(n.id);if(!f)return false;Page p{};std::size_t o=0;put32(p,o,NODE_MAGIC);p[o++]=n.leaf?1:0;put32(p,o,n.next);put32(p,o,static_cast<std::uint32_t>(n.keys.size()));for(std::size_t i=0;i<n.keys.size();i++){if(n.keys[i].size()>256){pool_.unpin(n.id);return false;}put32(p,o,static_cast<std::uint32_t>(n.keys[i].size()));if(o+n.keys[i].size()+4>PAGE_SIZE){pool_.unpin(n.id);return false;}std::memcpy(p.data()+o,n.keys[i].data(),n.keys[i].size());o+=n.keys[i].size();if(n.leaf){put32(p,o,static_cast<std::uint32_t>(n.values[i].size()));for(auto v:n.values[i]){if(o+8>PAGE_SIZE){pool_.unpin(n.id);return false;}put64(p,o,v);}}else put32(p,o,n.children[i]);}if(!n.leaf){if(o+4>PAGE_SIZE){pool_.unpin(n.id);return false;}put32(p,o,n.children.back());}f->page=p;pool_.unpin(n.id,true);return true;}
bool DiskBPlusTree::write_root(){Page p{};std::size_t o=0;put32(p,o,FILE_MAGIC);put32(p,o,root_);auto *f=pool_.fetch(0);if(!f)return false;f->page=p;pool_.unpin(0,true);return true;}
bool DiskBPlusTree::read_root(){auto *f=pool_.fetch(0);if(!f)return false;Page p=f->page;pool_.unpin(0);std::size_t o=0;if(get32(p,o)!=FILE_MAGIC)return false;root_=get32(p,o);return root_!=0 && root_<file_.page_count();}
bool DiskBPlusTree::insert_recursive(PageId id,const std::string &key,std::uint64_t rowid,Split &out){Node n;if(!load(id,n))return false;if(n.leaf){auto it=std::lower_bound(n.keys.begin(),n.keys.end(),key);auto pos=static_cast<std::size_t>(it-n.keys.begin());if(it!=n.keys.end()&&*it==key){auto &v=n.values[pos];if(std::find(v.begin(),v.end(),rowid)==v.end())v.push_back(rowid);return save(n);}n.keys.insert(it,key);n.values.insert(n.values.begin()+static_cast<std::ptrdiff_t>(pos),{rowid});if(n.keys.size()<=MAX_KEYS)return save(n);Node r;r.id=file_.allocate();if(!r.id)return false;r.leaf=true;auto mid=n.keys.size()/2;r.keys.assign(n.keys.begin()+static_cast<std::ptrdiff_t>(mid),n.keys.end());r.values.assign(n.values.begin()+static_cast<std::ptrdiff_t>(mid),n.values.end());n.keys.resize(mid);n.values.resize(mid);r.next=n.next;n.next=r.id;if(!save(n)||!save(r))return false;out={true,r.keys.front(),r.id};return true;}
auto ci=static_cast<std::size_t>(std::upper_bound(n.keys.begin(),n.keys.end(),key)-n.keys.begin());Split child;if(!insert_recursive(n.children[ci],key,rowid,child))return false;if(!child.split)return true;n.keys.insert(n.keys.begin()+static_cast<std::ptrdiff_t>(ci),child.separator);n.children.insert(n.children.begin()+static_cast<std::ptrdiff_t>(ci+1),child.right);if(n.keys.size()<=MAX_KEYS)return save(n);auto mid=n.keys.size()/2;Node r;r.id=file_.allocate();if(!r.id)return false;r.leaf=false;std::string sep=n.keys[mid];r.keys.assign(n.keys.begin()+static_cast<std::ptrdiff_t>(mid+1),n.keys.end());r.children.assign(n.children.begin()+static_cast<std::ptrdiff_t>(mid+1),n.children.end());n.keys.resize(mid);n.children.resize(mid+1);if(!save(n)||!save(r))return false;out={true,sep,r.id};return true;}
bool DiskBPlusTree::insert(const std::string &key,std::uint64_t rowid){if(!valid()||key.size()>256)return false;Split s;if(!insert_recursive(root_,key,rowid,s))return false;if(s.split){Node r;r.id=file_.allocate();if(!r.id)return false;r.leaf=false;r.keys.push_back(s.separator);r.children={root_,s.right};if(!save(r))return false;root_=r.id;if(!write_root())return false;}return true;}
std::vector<std::uint64_t> DiskBPlusTree::find(const std::string &key){std::vector<std::uint64_t> empty;if(!valid())return empty;PageId id=root_;for(;;){Node n;if(!load(id,n))return empty;if(n.leaf){auto it=std::lower_bound(n.keys.begin(),n.keys.end(),key);return it!=n.keys.end()&&*it==key?n.values[static_cast<std::size_t>(it-n.keys.begin())]:empty;}auto i=static_cast<std::size_t>(std::upper_bound(n.keys.begin(),n.keys.end(),key)-n.keys.begin());id=n.children[i];}}
bool DiskBPlusTree::sync(){return pool_.flush_all();}
}
