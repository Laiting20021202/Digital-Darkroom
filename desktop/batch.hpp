#pragma once
#include "session.hpp"
#include <atomic>
#include <functional>
#include <optional>
#include <sstream>
#include <iomanip>
#include <stdexcept>

struct Batch {
    struct Naming {
        std::string prefix;
        int start=1;
        bool original=false;
    };
    struct Result {
        size_t done=0,failed=0;
        std::string error;
        std::vector<std::string> failures;
    };
    std::atomic<size_t> completed=0;
    std::atomic<bool> cancel=false;
    Naming naming;
    std::function<void(const std::filesystem::path&,dd::Metadata&)> enrich;

    std::string filename(const std::filesystem::path& source,size_t index,dd::Format format) const {
        const auto& prefix=naming.prefix;
        if(naming.start<1 || prefix=="." || prefix==".." ||
           prefix.find_first_of("/\\")!=std::string::npos || prefix.find('\0')!=std::string::npos ||
           prefix.find_first_of("\r\n\t")!=std::string::npos)
            throw std::runtime_error("請輸入不含路徑的檔名前綴及正整數起始編號");
        std::ostringstream name;
        if(!prefix.empty()) name<<prefix<<'-';
        name<<std::setfill('0')<<std::setw(4)<<index+size_t(naming.start);
        if(prefix.empty()) name<<'-'<<source.stem().string();
        name<<(naming.original?source.extension().string():(format==dd::Format::jpeg?".jpg":".tif"));
        if(name.str().size()>255) throw std::runtime_error("輸出檔名過長");
        return name.str();
    }

    // One image at a time. No GTK objects cross the thread boundary.
    // The current photo is held read-only by the editor for this entire job.
    Result run(const std::vector<std::filesystem::path>& files,const Session& current,
               const std::filesystem::path& dir,const dd::ExportOptions& options,bool match) {
        Result result;
        completed=0;
        for(size_t i=0;i<files.size() && !cancel.load();++i) {
            const auto& path=files[i];
            auto target=path.filename();
            try {
                target=filename(path,i,options.format);
                if(naming.original) {
                    // Copies are byte-identical, including source EXIF and GPS.
                    dd::copy_original(path,dir/target);
                } else {
                    std::optional<Session> loaded;
                    if(path!=current.source) loaded=open_photo(path,&current);
                    const Session& photo=loaded?*loaded:current;
                    if(match && (photo.edits.process!=current.edits.process ||
                        photo.edits.v3!=current.edits.v3 || photo.edits.modern!=current.edits.modern))
                        throw std::runtime_error("顯影版本不同");
                    auto edits=match?apply_look(current.edits,photo.edits):photo.edits;
                    if(options.format==dd::Format::tiff32 && (!edits.modern || !edits.v3))
                        throw std::runtime_error("請先升級此照片的顯影版本");
                    auto output=options;
                    if(enrich) {
                        output.metadata=photo.original.metadata;
                        enrich(path,*output.metadata);
                    }
                    dd::export_image(photo.original,edits,dir/target,output);
                }
                ++result.done;
            } catch(const std::exception& err) {
                ++result.failed;
                result.failures.push_back(target.string()+" · "+err.what());
                if(result.error.empty()) result.error=result.failures.back();
            }
            completed=i+1;
        }
        return result;
    }
};
