#include "library.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sys/wait.h>

namespace fs=std::filesystem;

static void require(bool passed,const char* message) {
    if (!passed) throw std::runtime_error(message);
}

static std::string contents(const fs::path& file) {
    std::ifstream input(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),{}};
}

int main() {
    g_autofree char* temp=g_dir_make_tmp("dd-library-XXXXXX",nullptr);
    require(temp,"temporary data directory");
    g_setenv("XDG_DATA_HOME",temp,TRUE);
    fs::path dir=temp;
    auto a=dir/"天空;100% [a].jpg",b=dir/"B.jpg",link=dir/"link.jpg";
    std::ofstream(a)<<"original A";
    std::ofstream(b)<<"original B";
    fs::create_symlink(a,link);
    int errors=0,changes=0;
    Library first;
    first.error=[&](std::string){ ++errors; };
    first.changed=[&] {++changes;};
    first.select(link);
    first.rate(4);
    first.flag(1);
    require(first.mark(a)==Library::Mark{4,1},"canonical rating");
    require(!first.create("   ") && !first.create("x\ny"),"album validation");
    require(first.create("風景 ; [A]"),"create first album");
    require(first.add_files({a,b,link,dir/"absent",dir}),"add filmstrip");
    require(first.files()==Library::Paths{a,b},"canonical deduplication and ordering");
    require(first.create("收藏") && first.add_files({a}),"multiple memberships");
    require(!first.create("收藏"),"duplicate album");
    first.select(b);
    first.rate(5);
    first.flag(-1);
    first.filter(4,Library::any_flag,true);
    require(first.matches(a) && !first.matches(b),"combined album + stars filter");
    first.filter(4,-1,false);
    require(!first.matches(a) && first.matches(b),"rejected filter");
    first.filter(0,0,false);
    require(!first.matches(a) && first.matches(dir/"new"),"neutral filter");
    first.clear_filters();
    require(!first.filtered() && first.matches(b),"clear filters");
    require(changes>0,"change callback");
    Library second;
    require(second.reload() && second.choose("風景 ; [A]"),"reopen without loading a photo");
    Library::Paths opened;
    second.open=[&](Library::Paths paths){opened=std::move(paths);};
    second.open_album();
    require(opened==Library::Paths{a,b} && second.filtered(),"open selected album");
    require(second.remove_file(link) && second.files()==Library::Paths{b},"remove one membership");
    require(first.reload() && first.files()==Library::Paths{a},"other membership retained");
    require(first.mark(b)==Library::Mark{5,-1},"metadata survives reopening");

    // Two stale windows may change different fields on one file.
    first.select(a);
    second.select(a);
    first.rate(3);
    second.flag(0);
    require(first.reload() && first.mark(a)==Library::Mark{3,0},"merge separate updates");
    first.rate(1);
    second.error=[&](std::string){++errors;};
    int before=errors;
    second.rate(2);
    require(errors==before+1 && second.reload() && second.mark(a).stars==1,"reject stale same-field write");
    require(second.choose("收藏"),"select concurrently modified album");
    require(first.add_files({b}),"append to shared album");
    require(!second.delete_album(),"stale delete must not remove another window's additions");

    // Exercise the lock in competing processes, with independent metadata keys.
    pid_t pid=fork();
    require(pid>=0,"fork");
    auto write=[&](const fs::path& path) {
        Library writer;
        int failed=0;
        writer.error=[&](std::string){++failed;};
        writer.select(path);
        for (int i=1;i<=5;++i) writer.rate(i);
        return failed;
    };
    if (!pid) _exit(write(a));
    require(write(b)==0,"parent writer");
    int status;
    require(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0,"concurrent writer");
    require(first.reload() && first.mark(a).stars==5 && first.mark(b).stars==5,"both updates persist");
    require(first.delete_album() && first.mark(a).stars==5,"delete album retains metadata");
    require(contents(a)=="original A" && contents(b)=="original B","originals unchanged");

    // Empty touch submissions allocate against the latest locked catalog,
    // even when another window creates an album or frees a number.
    require(first.create("相簿 2") && first.add_files({a}),"manual numbered album");
    require(second.create("") && second.selected_album()=="相簿 1","automatic album name");
    require(first.create("") && first.selected_album()=="相簿 3","skip existing names");
    require(second.delete_album() && first.create("") && first.selected_album()=="相簿 1","reuse a gap");
    require(first.choose("相簿 2") && first.files()==Library::Paths{a},"keep existing album");
    struct Item {std::string name;};
    require(Library::numbered_name("版本",std::vector<Item>{{"版本 1"},{"版本 3"}},&Item::name)=="版本 2",
            "numbered versions and lens profiles");
    require(Library::numbered_name("預設集",std::vector<std::string>{"預設集 1","其他"})=="預設集 2",
            "numbered presets");
    auto missing=dir/"輸入.jpg", relocated=dir/"搬移.jpg";
    std::ofstream(missing)<<"original C";
    require(first.remember({a,b,missing}) && first.identify(missing,"digest"),"record identity");
    require(first.create("山區") && first.add_files({missing}) && first.set_folder("旅行") &&
            first.set_cover(missing) && first.cover()==missing && first.folder()=="旅行","album organization");
    auto m=first.metadata(missing);
    m.title="明月"; m.keywords="Hike, 夜景"; m.latitude="91"; m.longitude="120";
    require(!first.describe(missing,m),"reject invalid latitude");
    m.latitude="23.7";m.date="2026:12:31 12:00:00";
    require(first.describe(missing,m),"edit local metadata");
    first.clear_filters(); first.search("HIKE");
    require(first.matches(missing) && !first.matches(a),"case-insensitive metadata search");
    first.clear_filters();
    fs::rename(missing,relocated);
    auto before_relink=contents(Library::filename());
    require(first.assets(true)==Library::Paths{missing} && !first.relink(missing,relocated,"wrong") &&
            !first.relink(missing,dir,"digest") && !first.relink(missing,dir/"absent","digest") &&
            contents(Library::filename())==before_relink && first.cover()==missing,"failed relink is non-destructive");
    require(first.relink(missing,relocated,"digest"),"relink only the selected content");
    require(second.reload() && second.choose("山區") && second.cover()==relocated &&
            second.metadata(relocated)==m && second.day(relocated)=="2026:12:31","reopen catalog");
    require(second.create("已選") && second.choose("山區") && second.move_to("已選",{relocated}) &&
            second.files().empty() && second.choose("已選") && second.files()==Library::Paths{relocated} &&
            contents(relocated)=="original C","move between albums without moving originals");
    auto order=std::vector<size_t>{0,1,2};
    second.order=Library::Sort::rating;
    second.sort({relocated,a,b},order);
    require(order==std::vector<size_t>{1,2,0},"stable rating sort");
    const auto file=Library::filename();
    auto good=contents(file);
    int held=::open((file.string()+".lock").c_str(),O_RDWR);
    require(held>=0 && flock(held,LOCK_EX)==0,"hold catalog lock");
    before=errors;
    first.rate(1);
    require(errors==before+1 && contents(file)==good,"busy library never overwritten");
    close(held);
    auto changed=good;
    auto at=changed.find("stars=5");
    require(at!=std::string::npos,"fixture metadata");
    changed[at+6]='1';
    for (const auto& bad:{std::string{},std::string{"[Library]\nversion=42\n"},good.substr(0,good.size()/2),
                          changed,good+"[Unknown]\nkey=value\n"}) {
        std::ofstream(file,std::ios::binary)<<bad;
        before=errors;
        require(!first.reload(),"reject damaged metadata");
        first.rate(2);
        require(errors==before+2 && contents(file)==bad,"never replace damaged metadata");
    }
    fs::remove_all(dir);
    std::cout<<"library persistence, membership, filters, concurrency and corruption checks passed\n";
}
