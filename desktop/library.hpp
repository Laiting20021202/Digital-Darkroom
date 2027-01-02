#pragma once

#include "photo_info.hpp"
#include <gtk/gtk.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// The catalog stores references and labels only. No operation writes a photo.
struct Library {
    using Metadata=PhotoInfo;
    using Path=std::filesystem::path;
    using Paths=std::vector<Path>;
    struct Mark {
        int stars=0, flag=0;
        bool operator==(const Mark&) const = default;
    };
    std::function<void(Paths)> open;
    std::function<void()> organize,versions,information;
    enum class Sort { original, name, date, rating };
    Sort order=Sort::original;
    std::function<Paths()> photos;
    std::function<void()> changed;
    std::function<void(std::string)> error;
    static constexpr int any_flag=2;

private:
    struct Data {
        std::map<Path,Mark> marks;
        std::map<std::string,Paths> albums;
        std::map<Path,Metadata> catalog;
        std::map<std::string,std::string> folders;
        std::map<std::string,Path> covers;
        bool operator==(const Data&) const = default;
    } data;
    Path current;
    std::string album,query;
    GtkWidget *search_entry{},*sorting{};
    std::set<Path> members;
    int minimum=0, wanted=any_flag;
    bool only_album=false, ready=false, syncing=false;
    GtkWidget *panel{}, *names{}, *entry{}, *summary{}, *rating{}, *flags{}, *threshold{}, *filter_flag{},
              *album_filter{}, *load{}, *add_one{}, *add_all{}, *remove{}, *discard{}, *confirm{}, *clear{};
    std::vector<GtkWidget*> stars, picks;

    static Path normalize(const Path& path) {
        if (path.empty()) return {};
        std::error_code ec;
        auto absolute=std::filesystem::absolute(path,ec);
        if (ec) return {};
        auto resolved=std::filesystem::weakly_canonical(absolute,ec);
        return ec?absolute.lexically_normal():resolved;
    }

    static bool valid_name(const std::string& name) {
        return !name.empty() && g_utf8_validate(name.c_str(),-1,nullptr) &&
            g_utf8_strlen(name.c_str(),-1)<=64 &&
            std::none_of(name.begin(),name.end(),[](unsigned char c){return c<32 || c==127;});
    }

    static void check(bool ok) {
        if (!ok) throw std::runtime_error("相簿資料損壞或版本不支援，已保留原檔");
    }

    // Escape arbitrary Unix filename bytes, including ';', newlines and non-UTF-8.
    static std::string encode_path(const Path& p) {
        g_autofree char* encoded=g_uri_escape_string(p.c_str(),"/",FALSE);
        return encoded;
    }
    static Path decode_path(const char* encoded) {
        check(encoded);
        g_autofree char* value=g_uri_unescape_string(encoded,nullptr);
        check(value && g_path_is_absolute(value));
        Path p(value);
        check(p.lexically_normal()==p);
        return p;
    }

    static std::string encode(const Data& d,int version=2) {
        g_autoptr(GKeyFile) f=g_key_file_new();
        g_key_file_set_integer(f,"Library","version",version);
        g_key_file_set_uint64(f,"Library","marks",d.marks.size());
        g_key_file_set_uint64(f,"Library","albums",d.albums.size());
        size_t i=0;
        for (const auto& [path,m]:d.marks) {
            auto group="Photo"+std::to_string(i++);
            g_key_file_set_string(f,group.c_str(),"path",encode_path(path).c_str());
            g_key_file_set_integer(f,group.c_str(),"stars",m.stars);
            g_key_file_set_integer(f,group.c_str(),"flag",m.flag);
        }
        i=0;
        for (const auto& [name,files]:d.albums) {
            auto group="Album"+std::to_string(i++);
            g_key_file_set_string(f,group.c_str(),"name",name.c_str());
            std::string list;
            for (auto& p:files) list+=encode_path(p)+";";
            g_key_file_set_value(f,group.c_str(),"paths",list.c_str());
        }
        if(version>=2) {
            g_key_file_set_uint64(f,"Library","catalog",d.catalog.size());
            i=0;
            for(const auto& [path,m]:d.catalog) {
                auto group="Asset"+std::to_string(i++);
                g_key_file_set_string(f,group.c_str(),"path",encode_path(path).c_str());
                for(size_t j=0;j<m.keys.size();++j)
                    if(!(m.*m.fields[j]).empty()) g_key_file_set_string(f,group.c_str(),m.keys[j],(m.*m.fields[j]).c_str());
            }
            i=0;
            for(const auto& [name,files]:d.albums) {
                auto group="Album"+std::to_string(i++);
                if(auto it=d.folders.find(name);it!=d.folders.end()) g_key_file_set_string(f,group.c_str(),"folder",it->second.c_str());
                if(auto it=d.covers.find(name);it!=d.covers.end()) g_key_file_set_string(f,group.c_str(),"cover",encode_path(it->second).c_str());
            }
        }
        g_autofree char* payload=g_key_file_to_data(f,nullptr,nullptr);
        g_autofree char* hash=g_compute_checksum_for_string(G_CHECKSUM_SHA256,payload,-1);
        g_key_file_set_string(f,"Integrity","sha256",hash);
        g_autofree char* bytes=g_key_file_to_data(f,nullptr,nullptr);
        return bytes;
    }

    static Data read() {
        Data d;
        auto path=filename();
        struct stat info{};
        if (lstat(path.c_str(),&info)<0) {
            if (errno==ENOENT) return d;
            throw std::runtime_error("無法檢查本機相簿");
        }
        check(S_ISREG(info.st_mode));
        g_autofree char* bytes=nullptr;
        gsize len=0;
        if (!g_file_get_contents(path.c_str(),&bytes,&len,nullptr))
            throw std::runtime_error("讀取本機相簿失敗，未寫入任何資料");
        g_autoptr(GKeyFile) f=g_key_file_new();
        check(g_key_file_load_from_data(f,bytes,len,G_KEY_FILE_NONE,nullptr));
        int version=g_key_file_get_integer(f,"Library","version",nullptr);
        check(version==1 || version==2);
        auto n=g_key_file_get_uint64(f,"Library","marks",nullptr);
        auto a=g_key_file_get_uint64(f,"Library","albums",nullptr);
        check(n<=len && a<=len);
        for (size_t i=0;i<n;++i) {
            auto group="Photo"+std::to_string(i);
            g_autofree char* p=g_key_file_get_string(f,group.c_str(),"path",nullptr);
            Mark m{g_key_file_get_integer(f,group.c_str(),"stars",nullptr),
                   g_key_file_get_integer(f,group.c_str(),"flag",nullptr)};
            check(m.stars>=0 && m.stars<=5 && m.flag>=-1 && m.flag<=1);
            check(d.marks.emplace(decode_path(p),m).second);
        }
        for (size_t i=0;i<a;++i) {
            auto group="Album"+std::to_string(i);
            g_autofree char* name=g_key_file_get_string(f,group.c_str(),"name",nullptr);
            check(name && valid_name(name));
            auto [it,created]=d.albums.emplace(name,Paths{});
            check(created);
            gsize count=0;
            g_auto(GStrv) list=g_key_file_get_string_list(f,group.c_str(),"paths",&count,nullptr);
            check(list);
            std::set<Path> seen;
            for (size_t j=0;j<count;++j) {
                auto p=decode_path(list[j]);
                check(seen.insert(p).second);
                it->second.push_back(std::move(p));
            }
            if (version>=2) {
                g_autofree char* folder=g_key_file_get_string(f,group.c_str(),"folder",nullptr);
                if(folder) {check(valid_name(folder));d.folders[name]=folder;}
                g_autofree char* cover=g_key_file_get_string(f,group.c_str(),"cover",nullptr);
                if(cover) {auto key=decode_path(cover); check(seen.contains(key)); d.covers[name]=key;}
            }
        }
        if(version>=2) {
            auto count=g_key_file_get_uint64(f,"Library","catalog",nullptr);
            check(count<=len);
            for(size_t i=0;i<count;++i) {
                auto group="Asset"+std::to_string(i);
                g_autofree char* path=g_key_file_get_string(f,group.c_str(),"path",nullptr);
                Metadata m;
                for(size_t j=0;j<m.keys.size();++j) {
                    g_autofree char* value=g_key_file_get_string(f,group.c_str(),m.keys[j],nullptr);
                    if(value) m.*m.fields[j]=value;
                }
                check(m.valid() && d.catalog.emplace(decode_path(path),std::move(m)).second);
            }
        }
        // Reject missing, repeated or unknown fields, bad numbers and truncation.
        check(encode(d,version)==std::string_view(bytes,len));
        return d;
    }

    struct Lock {
        int fd=-1;
        explicit Lock(const Path& path) {
            if (g_mkdir_with_parents(path.parent_path().c_str(),0700))
                throw std::runtime_error("無法建立本機相簿目錄");
            fd=::open((path.string()+".lock").c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
            if (fd<0) throw std::runtime_error("無法開啟本機相簿鎖");
            const auto deadline=g_get_monotonic_time()+200000;
            while (flock(fd,LOCK_EX|LOCK_NB)<0) {
                if ((errno==EWOULDBLOCK || errno==EINTR) && g_get_monotonic_time()<deadline) {
                    g_usleep(2000);
                    continue;
                }
                close(fd);
                throw std::runtime_error("其他視窗正在更新相簿，請稍後重試");
            }
        }
        ~Lock() { close(fd); }
    };

    bool fail(const std::string& message) {
        if (error) error(message);
        return false;
    }

    void install(Data next) {
        if (confirm) gtk_widget_set_visible(confirm,FALSE);
        data=std::move(next);
        ready=true;
        if (!data.albums.contains(album)) {
            album=data.albums.empty()?"":data.albums.begin()->first;
            only_album=false;
        }
        members.clear();
        if (!album.empty()) {
            const auto& files=data.albums.at(album);
            members.insert(files.begin(),files.end());
        }
        sync();
    }

    template<class Fn> bool change(Fn apply) {
        try {
            Data next;
            {
                const auto path=filename();
                Lock lock(path);
                // Always apply a field-level change to the latest on-disk snapshot.
                next=read();
                apply(next);
                auto bytes=encode(next);
                auto flags=GFileSetContentsFlags(G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE);
                if (!g_file_set_contents_full(path.c_str(),bytes.data(),bytes.size(),flags,0600,nullptr))
                    throw std::runtime_error("無法儲存相簿，請檢查本機寫入權限與空間");
            }
            install(std::move(next));
            if (changed) changed();
            return true;
        } catch (const std::exception& e) {
            sync();
            return fail(e.what());
        }
    }

    void update(int Mark::*field,int value) {
        if (current.empty()) { fail("請先選取相片"); return; }
        change([&](Data& d) {
            auto& m=d.marks[current];
            if (ready && m.*field!=lookup(current).*field && m.*field!=value)
                throw std::runtime_error("另一個視窗改過這項標記，請重開相簿確認");
            m.*field=value;
            if (m==Mark{}) d.marks.erase(current);
        });
    }

    Mark lookup(const Path& path) const {
        auto it=data.marks.find(path);
        return it==data.marks.end()?Mark{}:it->second;
    }

public:
    static Path filename() { return Path(g_get_user_data_dir())/"digital-darkroom"/"library.ini"; }

    bool reload() {
        try {
            auto latest=read();
            bool different=ready && latest!=data;
            install(std::move(latest));
            if (different && changed) changed();
            return true;
        } catch (const std::exception& e) { return fail(e.what()); }
    }

    void select(const Path& path) {
        current=normalize(path);
        if (!ready) reload();
        sync();
    }

    Mark mark(const Path& path) const {
        if (data.marks.empty()) return {};
        return lookup(data.marks.contains(path)?path:normalize(path));
    }

    void rate(int value) {
        if (value<0 || value>5) { fail("星等須為 0 到 5"); return; }
        update(&Mark::stars,value);
    }
    void flag(int value) {
        if (value<-1 || value>1) { fail("旗標值無效"); return; }
        update(&Mark::flag,value);
    }
    bool filtered() const { return minimum || wanted!=any_flag || only_album || !query.empty(); }
    bool matches(const Path& path) const {
        if (!filtered()) return true;
        auto p=(members.contains(path) || data.marks.contains(path))?path:normalize(path);
        if (only_album && !members.contains(p)) return false;
        if(!query.empty()) {
            auto item=metadata(p);
            g_autofree char* name=g_filename_display_basename(p.c_str());
            std::string value=name;
            for(size_t i=0;i+1<item.fields.size();++i) value+=" "+(item.*item.fields[i]);
            g_autofree char* folded=g_utf8_casefold(value.c_str(),-1);
            if(std::string_view(folded).find(query)==std::string_view::npos) return false;
        }
        auto m=lookup(p);
        return m.stars>=minimum && (wanted==any_flag || wanted==m.flag);
    }

    void filter(int stars_at_least,int flag_value,bool restrict_album) {
        if (stars_at_least<0 || stars_at_least>5 || flag_value<-1 || flag_value>any_flag) return;
        minimum=stars_at_least;
        wanted=flag_value;
        only_album=restrict_album && !album.empty();
        sync();
        if (changed) changed();
    }
    void clear_filters() {
        query.clear();
        if(search_entry) gtk_editable_set_text(GTK_EDITABLE(search_entry),"");
        filter(0,any_flag,false);
    }
    Metadata metadata(const Path& path) const {
        auto it=data.catalog.find(data.catalog.contains(path)?path:normalize(path));
        return it==data.catalog.end()?Metadata{}:it->second;
    }
    std::string day(const Path& p) const {return metadata(p).date.substr(0,10);}
    bool remember(const Paths& paths) {
        std::map<Path,Metadata> batch;
        for(const auto& path:paths) {
            std::error_code ec;
            auto key=normalize(path);
            if(!key.empty() && !data.catalog.contains(key) && !batch.contains(key) &&
               std::filesystem::is_regular_file(key,ec)) batch.emplace(key,read_photo_info(key));
        }
        if(batch.empty()) return true;
        return change([&](Data& d){ d.catalog.merge(batch); });
    }
    bool identify(const Path& path,const std::string& id) {
        auto p=normalize(path);
        if(p.empty() || id.empty() || metadata(p).identity==id) return true;
        return change([&](Data& d){
            auto& value=d.catalog[p];
            if(!value.identity.empty() && value.identity!=id)
                throw std::runtime_error("檔案內容已更換，請核對圖庫路徑");
            value.identity=id;
        });
    }
    bool describe(const Path& path,const Metadata& m) {
        auto p=normalize(path);
        if(p.empty() || !m.valid()) return fail("請檢查文字長度並同時輸入有效的經緯度");
        auto original=metadata(p);
        return change([&](Data& d){
            auto& value=d.catalog[p];
            if(value!=original || value.identity!=m.identity)
                throw std::runtime_error("相片資訊已由另一個工作階段修改，請重新載入");
            value=m;
        });
    }
    Paths assets(bool missing_only=false) const {
        Paths p;
        std::error_code ec;
        for(const auto& [key,info]:data.catalog)
            if(!missing_only || !std::filesystem::is_regular_file(key,ec)) p.push_back(key);
        return p;
    }
    void open_all() {
        if(!reload()) return;
        auto paths=assets();
        std::erase_if(paths,[](const Path& p){std::error_code ec; return !std::filesystem::is_regular_file(p,ec);});
        if(paths.empty()) { fail("圖庫沒有可讀取的相片"); return; }
        clear_filters();
        if(panel) if(auto* pop=gtk_widget_get_ancestor(panel,GTK_TYPE_POPOVER)) gtk_popover_popdown(GTK_POPOVER(pop));
        if(open) open(std::move(paths));
    }
    bool relink(const Path& missing,const Path& replacement,const std::string& id) {
        auto from=normalize(missing), to=normalize(replacement);
        return change([&](Data& d) {
            if(!d.catalog.contains(from) || std::filesystem::exists(from) || !std::filesystem::is_regular_file(to))
                throw std::runtime_error("請選取遺失的記錄與正確的新檔案");
            if(id.empty() || (!d.catalog.at(from).identity.empty() && d.catalog.at(from).identity!=id))
                throw std::runtime_error("檔案內容不符，已保留圖庫記錄");
            if(d.catalog.contains(to) || d.marks.contains(to))
                throw std::runtime_error("新位置已有獨立記錄，未合併相片");
            auto info=d.catalog.at(from);
            info.identity=id;
            d.catalog.emplace(to,std::move(info)); d.catalog.erase(from);
            if(d.marks.contains(from)) {d.marks[to]=d.marks.at(from);d.marks.erase(from);}
            for(auto& [name,paths]:d.albums) {
                if(std::find(paths.begin(),paths.end(),from)==paths.end()) continue;
                if(std::find(paths.begin(),paths.end(),to)==paths.end()) std::replace(paths.begin(),paths.end(),from,to);
                else std::erase(paths,from);
                if(d.covers.contains(name) && d.covers.at(name)==from) d.covers[name]=to;
            }
        });
    }
    void focus_search(GtkWidget* catalog) {
        gtk_menu_button_popup(GTK_MENU_BUTTON(catalog));
        if(search_entry) gtk_widget_grab_focus(search_entry);
    }
    void search(const std::string& words) {
        g_autofree char* folded=g_utf8_casefold(words.c_str(),-1);
        query=folded;
        sync();
        if(changed) changed();
    }
    void sort(const Paths& paths,std::vector<size_t>& indices) const {
        if(order==Sort::original) return;
        if(order==Sort::rating) {
            std::stable_sort(indices.begin(),indices.end(),[&](size_t a,size_t b){return mark(paths[a]).stars>mark(paths[b]).stars;});
            return;
        }
        std::vector<std::string> values(paths.size());
        for(auto i:indices) values[i]=order==Sort::date?metadata(paths[i]).date:paths[i].filename().string();
        std::stable_sort(indices.begin(),indices.end(),[&](size_t a,size_t b){return values[a]<values[b];});
    }
    std::vector<std::string> albums() const {
        std::vector<std::string> result;
        for(auto& [name,paths]:data.albums) result.push_back(name);
        return result;
    }
    std::string folder() const {return data.folders.contains(album)?data.folders.at(album):"";}
    Path cover() const {
        if(data.covers.contains(album)) return data.covers.at(album);
        return files().empty()?Path{}:files().front();
    }
    bool set_folder(const std::string& name) {
        if(!name.empty() && !valid_name(name)) return fail("請檢查檔案夾名稱");
        return change([&](Data& d){
            if(!d.albums.contains(album)) throw std::runtime_error("請先建立相簿");
            if(name.empty()) d.folders.erase(album);
            else d.folders[album]=name;
        });
    }
    bool set_cover(const Path& file) {
        auto p=normalize(file);
        return change([&](Data& d){
            if(!d.albums.contains(album) || std::find(d.albums.at(album).begin(),d.albums.at(album).end(),p)==d.albums.at(album).end())
                throw std::runtime_error("請先將目前相片加入所選相簿");
            d.covers[album]=p;
        });
    }
    bool move_to(const std::string& target,const Paths& paths) {
        if(paths.empty() || target==album) return fail("請選取相片及另一個相簿");
        return change([&](Data& d){
            if(!d.albums.contains(album) || !d.albums.contains(target)) throw std::runtime_error("相簿已不存在");
            auto& src=d.albums.at(album);auto& dst=d.albums.at(target);
            for(auto& file:paths) {
                auto key=normalize(file);
                if(!std::erase(src,key)) throw std::runtime_error("來源相簿未包含所有選取相片");
                if(d.covers.contains(album) && d.covers.at(album)==key) d.covers.erase(album);
                if(std::find(dst.begin(),dst.end(),key)==dst.end()) dst.push_back(key);
            }
        });
    }


    const std::string& selected_album() const { return album; }
    const Paths& files() const {
        static const Paths none;
        return album.empty()?none:data.albums.at(album);
    }

    bool choose(const std::string& name) {
        if (!data.albums.contains(name)) return fail("找不到指定相簿");
        if (confirm) gtk_widget_set_visible(confirm,FALSE);
        album=name;
        members.clear();
        members.insert(files().begin(),files().end());
        sync();
        if (only_album && changed) changed();
        return true;
    }
    // Use the first free number, including gaps left by deleted items. The
    // storage layer still checks for collisions at the time of the write.
    template<class Items,class Key=std::identity>
    static std::string numbered_name(const char* prefix,const Items& items,Key key={}) {
        std::set<std::string> used;
        for(const auto& item:items) used.insert(std::invoke(key,item));
        for(size_t i=1;;++i) {
            auto name=prefix+std::string(" ")+std::to_string(i);
            if(!used.contains(name)) return name;
        }
    }
    bool create(std::string name) {
        auto start=name.find_first_not_of(' ');
        if(!name.empty()) {
            if(start==std::string::npos || !valid_name(name)) return fail("請輸入有效的相簿名稱，最多 64 個字");
            name=name.substr(start,name.find_last_not_of(' ')-start+1);
        }
        if (!change([&](Data& d) {
            if(name.empty()) name=numbered_name("相簿",d.albums,[](const auto& item){return item.first;});
            if (!d.albums.emplace(name,Paths{}).second) throw std::runtime_error("已有同名相簿");
        })) return false;
        return choose(name);
    }
    bool add_files(const Paths& paths) {
        if (album.empty()) return fail("請先建立相簿");
        Paths incoming;
        for (const auto& p:paths) {
            auto file=normalize(p);
            std::error_code ec;
            if (!file.empty() && std::filesystem::is_regular_file(file,ec)) incoming.push_back(file);
        }
        if (incoming.empty()) return fail("沒有可加入的本機檔案");
        return change([&](Data& d) {
            auto it=d.albums.find(album);
            if (it==d.albums.end()) throw std::runtime_error("相簿已由另一個視窗移除");
            auto& items=it->second;
            std::set<Path> seen(items.begin(),items.end());
            for (auto& p:incoming) if (seen.insert(p).second) items.push_back(std::move(p));
        });
    }
    bool remove_file(const Path& path) {
        auto key=normalize(path);
        return change([&](Data& d) {
            auto it=d.albums.find(album);
            if (it==d.albums.end() || !std::erase(it->second,key))
                throw std::runtime_error("相簿內找不到這張相片");
            if(d.covers.contains(album) && d.covers.at(album)==key) d.covers.erase(album);
        });
    }
    bool delete_album() {
        return change([&](Data& d) {
            auto it=d.albums.find(album);
            if (it==d.albums.end() || it->second!=files())
                throw std::runtime_error("相簿內容已變更，請重開相簿確認");
            d.albums.erase(it); d.folders.erase(album); d.covers.erase(album);
        });
    }
    void open_album() {
        const auto requested=album;
        if (!reload()) return;
        if (requested!=album) { fail("相簿已於其他視窗變更，請重新選取"); return; }
        Paths available;
        for (const auto& p:files()) {
            std::error_code ec;
            if (std::filesystem::is_regular_file(p,ec)) available.push_back(p);
        }
        if (available.empty()) { fail("相簿沒有可開啟的檔案，請檢查原檔位置"); return; }
        if (panel) {
            auto* pop=gtk_widget_get_ancestor(panel,GTK_TYPE_POPOVER);
            if (pop) gtk_popover_popdown(GTK_POPOVER(pop));
        }
        size_t missing=files().size()-available.size();
        filter(0,any_flag,true);
        if (open) open(std::move(available));
        if (missing) fail(std::to_string(missing)+" 張原檔不在原位置，已保留相簿紀錄");
    }

private:
    static GtkWidget* place(GtkWidget* parent,GtkWidget* child,const char* style=nullptr,bool expand=false) {
        gtk_box_append(GTK_BOX(parent),child);
        if (style) gtk_widget_add_css_class(child,style);
        gtk_widget_set_hexpand(child,expand);
        return child;
    }
    GtkWidget* row() { return place(panel,gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5)); }
    static GtkWidget* title(GtkWidget* line,const char* text) {
        auto* w=place(line,gtk_label_new(text),"heading",true);
        gtk_label_set_xalign(GTK_LABEL(w),0);
        return w;
    }
    GtkWidget* action(GtkWidget* line,const char* name,GCallback fn,bool toggle=false) {
        auto* b=place(line,toggle?gtk_toggle_button_new_with_label(name):gtk_button_new_with_label(name),"compact");
        g_signal_connect(b,"clicked",fn,this);
        return b;
    }

    void sync() {
        if (!panel || syncing) return;
        syncing=true;
        bool has=!album.empty(), selected=!current.empty();
        gtk_label_set_text(GTK_LABEL(summary),has?(std::to_string(files().size())+" 張").c_str():"尚無相簿");
        auto* model=GTK_STRING_LIST(gtk_drop_down_get_model(GTK_DROP_DOWN(names)));
        guint index=0,n=0;
        std::vector<std::string> labels;
        std::vector<const char*> entries;
        for (const auto& [key,items]:data.albums) {
            if (key==album) index=n;
            labels.push_back(data.folders.contains(key)?data.folders.at(key)+"  /  "+key:key);
            ++n;
        }
        for(auto& label:labels) entries.push_back(label.c_str());
        if (entries.empty()) entries.push_back("請先建立相簿");
        auto count=g_list_model_get_n_items(G_LIST_MODEL(model));
        bool replace=entries.size()!=count;
        for (guint i=0;!replace && i<count;++i)
            replace=g_strcmp0(entries[i],gtk_string_list_get_string(model,i))!=0;
        if (replace) {
            entries.push_back(nullptr);
            gtk_string_list_splice(model,0,count,entries.data());
        }
        gtk_drop_down_set_selected(GTK_DROP_DOWN(names),index);
        gtk_widget_set_sensitive(names,has);
        gtk_widget_set_sensitive(load,has && !members.empty());
        gtk_widget_set_sensitive(discard,has);
        gtk_widget_set_sensitive(add_one,has && selected && !members.contains(current));
        gtk_widget_set_sensitive(add_all,has && bool(photos));
        gtk_widget_set_sensitive(remove,has && members.contains(current));
        gtk_widget_set_sensitive(rating,selected);
        gtk_widget_set_sensitive(flags,selected);
        const auto m=lookup(current);
        for (int i=0;i<6;++i) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(stars[i]),m.stars==i);
        for (int i=0;i<3;++i) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(picks[i]),m.flag==1-i);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(threshold),minimum);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(filter_flag),any_flag-wanted);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(album_filter),only_album);
        gtk_widget_set_sensitive(album_filter,has);
        gtk_widget_set_sensitive(clear,filtered());
        syncing=false;
    }

    void create_entered() {
        std::string name=gtk_editable_get_text(GTK_EDITABLE(entry));
        if(name.find_first_not_of(' ')==std::string::npos) name.clear();
        if (create(name))
            gtk_editable_set_text(GTK_EDITABLE(entry),"");
    }

public:
    GtkWidget* build() {
        panel=gtk_box_new(GTK_ORIENTATION_VERTICAL,7);
        gtk_widget_set_size_request(panel,308,-1);
        gtk_widget_set_margin_start(panel,8); gtk_widget_set_margin_end(panel,8);
        gtk_widget_set_margin_top(panel,6); gtk_widget_set_margin_bottom(panel,6);
        auto* line=row();
        action(line,"所有相片",G_CALLBACK(+[](GtkButton*,Library* l){l->open_all();}));
        action(line,"資訊",G_CALLBACK(+[](GtkButton*,Library* l){if(l->information) l->information();}));
        action(line,"版本",G_CALLBACK(+[](GtkButton*,Library* l){if(l->versions) l->versions();}));
        action(line,"整理",G_CALLBACK(+[](GtkButton*,Library* l){if(l->organize) l->organize();}));
        line=row();
        search_entry=place(line,gtk_search_entry_new(),nullptr,true);
        g_object_set(search_entry,"placeholder-text","關鍵字、檔名、相機、日期",nullptr);
        g_signal_connect(search_entry,"search-changed",G_CALLBACK(+[](GtkSearchEntry* entry,Library* l){
            l->search(gtk_editable_get_text(GTK_EDITABLE(entry)));
        }),this);
        const char* modes[]={"原始順序","檔案名稱","拍攝日期","星等",nullptr};
        sorting=place(line,gtk_drop_down_new_from_strings(modes),"color-control");
        g_signal_connect(sorting,"notify::selected",G_CALLBACK(+[](GtkDropDown* w,GParamSpec*,Library* l){
            l->order=Sort(gtk_drop_down_get_selected(w));
            if(l->changed) l->changed();
        }),this);
        line=row();
        title(line,"本機相簿");
        summary=place(line,gtk_label_new(""),"muted");
        const char* placeholder[]={"請先建立相簿",nullptr};
        line=row();
        names=place(line,gtk_drop_down_new_from_strings(placeholder),"color-control",true);
        gtk_accessible_update_property(GTK_ACCESSIBLE(names),GTK_ACCESSIBLE_PROPERTY_LABEL,"相簿",-1);
        auto* factory=gtk_signal_list_item_factory_new();
        g_signal_connect(factory,"setup",G_CALLBACK(+[](GtkSignalListItemFactory*,GtkListItem* item,gpointer) {
            auto* label=gtk_label_new(nullptr);
            gtk_label_set_xalign(GTK_LABEL(label),0);
            gtk_label_set_ellipsize(GTK_LABEL(label),PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(label),16);
            gtk_list_item_set_child(item,label);
        }),nullptr);
        g_signal_connect(factory,"bind",G_CALLBACK(+[](GtkSignalListItemFactory*,GtkListItem* item,gpointer) {
            auto* label=gtk_list_item_get_child(item);
            auto* value=gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(item)));
            gtk_label_set_text(GTK_LABEL(label),value);
            gtk_widget_set_tooltip_text(label,value);
        }),nullptr);
        gtk_drop_down_set_factory(GTK_DROP_DOWN(names),factory);
        g_object_unref(factory);
        g_signal_connect(names,"notify::selected",G_CALLBACK(+[](GtkDropDown* w,GParamSpec*,Library* self) {
            auto* item=gtk_drop_down_get_selected_item(w);
            if (self->syncing || !item) return;
            gtk_widget_set_visible(self->confirm,FALSE);
            auto index=gtk_drop_down_get_selected(w);
            if(index<self->data.albums.size()) self->choose(std::next(self->data.albums.begin(),index)->first);
        }),this);
        load=action(line,"開啟",G_CALLBACK(+[](GtkButton*,Library* self){ self->open_album(); }));
        discard=action(line,"刪除",G_CALLBACK(+[](GtkButton*,Library* self){
            gtk_widget_set_visible(self->confirm,TRUE);
        }));
        confirm=row();
        place(confirm,gtk_label_new("只刪相簿，保留原檔"),"caption",true);
        action(confirm,"取消",G_CALLBACK(+[](GtkButton*,Library* self){gtk_widget_set_visible(self->confirm,FALSE);}));
        action(confirm,"確認刪除",G_CALLBACK(+[](GtkButton*,Library* self){
            gtk_widget_set_visible(self->confirm,FALSE);
            self->delete_album();
        }));
        gtk_widget_set_visible(confirm,FALSE);
        line=row();
        entry=place(line,gtk_entry_new(),nullptr,true);
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry),"相簿名稱，留空自動編號");
        gtk_entry_set_max_length(GTK_ENTRY(entry),64);
        gtk_editable_set_width_chars(GTK_EDITABLE(entry),12);
        g_signal_connect(entry,"activate",G_CALLBACK(+[](GtkEntry*,Library* self){self->create_entered();}),this);
        action(line,"建立",G_CALLBACK(+[](GtkButton*,Library* self){self->create_entered();}));
        line=row();
        gtk_box_set_homogeneous(GTK_BOX(line),TRUE);
        add_one=action(line,"加入目前",G_CALLBACK(+[](GtkButton*,Library* self){ self->add_files({self->current}); }));
        add_all=action(line,"加入全部",G_CALLBACK(+[](GtkButton*,Library* self){
            if (self->photos) self->add_files(self->photos());
        }));
        remove=action(line,"移除目前",G_CALLBACK(+[](GtkButton*,Library* self){self->remove_file(self->current);}));
        gtk_widget_set_tooltip_text(remove,"只從這本相簿移除，保留原始檔案");
        place(panel,gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        title(row(),"資訊與評等");
        rating=row();
        gtk_box_set_homogeneous(GTK_BOX(rating),TRUE);
        for (int i=0;i<6;++i) {
            auto* b=action(rating,i?(std::to_string(i)+" ★").c_str():"無星",G_CALLBACK(+[](GtkButton* b,Library* self) {
                self->rate(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b),"stars")));
            }),true);
            g_object_set_data(G_OBJECT(b),"stars",GINT_TO_POINTER(i));
            stars.push_back(b);
        }
        flags=row();
        gtk_box_set_homogeneous(GTK_BOX(flags),TRUE);
        for (auto name:{"已挑選","未標註","已拒絕"}) {
            auto* b=action(flags,name,G_CALLBACK(+[](GtkButton* b,Library* self) {
                self->flag(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b),"flag")));
            }),true);
            g_object_set_data(G_OBJECT(b),"flag",GINT_TO_POINTER(1-int(picks.size())));
            picks.push_back(b);
        }
        place(panel,gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        line=row();
        title(line,"篩選相片");
        clear=action(line,"全部顯示",G_CALLBACK(+[](GtkButton*,Library* self){self->clear_filters();}));
        line=row();
        gtk_box_set_homogeneous(GTK_BOX(line),TRUE);
        const char* limits[]={"不限星等","1 星以上","2 星以上","3 星以上","4 星以上","5 星",nullptr};
        const char* states[]={"不限旗標","已挑選","未標註","已拒絕",nullptr};
        threshold=place(line,gtk_drop_down_new_from_strings(limits),"color-control");
        filter_flag=place(line,gtk_drop_down_new_from_strings(states),"color-control");
        for (auto* w:{threshold,filter_flag}) {
            g_signal_connect(w,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,Library* self) {
                if (!self->syncing) self->filter(int(gtk_drop_down_get_selected(GTK_DROP_DOWN(self->threshold))),
                    any_flag-int(gtk_drop_down_get_selected(GTK_DROP_DOWN(self->filter_flag))),self->only_album);
            }),this);
        }
        album_filter=place(panel,gtk_check_button_new_with_label("只顯示所選相簿"));
        g_signal_connect(album_filter,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Library* self){
            if (!self->syncing) self->filter(self->minimum,self->wanted,gtk_check_button_get_active(b));
        }),this);
        g_signal_connect(panel,"map",G_CALLBACK(+[](GtkWidget*,Library* self) {
            gtk_widget_set_visible(self->confirm,FALSE);
            self->reload();
        }),this);
        if (!ready) reload();
        sync();
        auto* scroll=gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll),390);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll),TRUE);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),panel);
        return scroll;
    }
};
