#pragma once
#include "thumbnail.hpp"
#include <atomic>
#include <functional>
#include <set>
#include <stdexcept>

struct SelectionResult {
    size_t done=0,skipped=0,failed=0;
    bool cancelled=false;
    std::vector<std::filesystem::path> changed;
    std::vector<std::pair<std::filesystem::path,std::string>> errors,details;
};

// Keep current frozen from persist() until this worker has joined. A target
// sharing its content can reuse the held lock but must never mutate the UI.
inline SelectionResult selection_paste(const std::vector<std::filesystem::path>& targets,
        const Session& current,const dd::Edits& copied,const std::function<dd::Edits(dd::Edits)>& apply,
        std::atomic_bool& cancel,const std::filesystem::path& copied_recipe={}) {
    SelectionResult result;
    std::set<std::string> seen{(copied_recipe.empty()?current.recipe:copied_recipe).stem().string()};
    auto compatible=[]<class T>(const T& a,const T& b) {
        if(a.v3!=b.v3 || a.modern!=b.modern) return false;
        if constexpr(requires {a.process;}) return a.process==b.process;
        return true;
    };
    for(auto& path:targets) {
        if(cancel.load()) break;
        try {
            auto id=file_identity(path);
            if(!seen.insert(id).second) {++result.skipped; result.details.emplace_back(path,"來源或內容重複"); continue;}
            if(cancel.load()) break;
            Session s;
            if(current.recipe.stem()==id) {
                s.recipe=current.recipe;
                s.lock=current.lock;
                s.edits=current.edits;
                s.legacy=current.legacy;
            } else {
                s=open_photo(path,&current);
                if(s.recipe.stem()!=id) throw std::runtime_error("相片內容已變更");
            }
            if(!compatible(s.edits,copied)) throw std::runtime_error("顯影版本不同，請先升級顯影");
            auto next=apply(s.edits);
            if(!compatible(s.edits,next)) throw std::runtime_error("貼上設定不可改變顯影版本");
            if(next==s.edits) {++result.skipped; result.details.emplace_back(path,"設定相同"); continue;}
            if(cancel.load()) break;
            save_version(s,"",true);
            s.edits=std::move(next);
            if(!save_edits(s)) throw std::runtime_error("無法寫入編輯，已保留變更前的自動版本");
            if(s.small.width) save_thumbnail(s);
            result.details.emplace_back(path,"已套用");
            ++result.done;
            result.changed.push_back(s.recipe==current.recipe?current.source:path);
        } catch(const std::exception& ex) {
            ++result.failed;
            result.details.emplace_back(path,ex.what());
            result.errors.emplace_back(path,ex.what());
        }
    }
    result.cancelled=cancel.load();
    for(size_t i=result.details.size();i<targets.size();++i) result.details.emplace_back(targets[i],"已取消");
    return result;
}
