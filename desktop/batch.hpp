#pragma once
#include "session.hpp"
#include <atomic>
#include <optional>
#include <sstream>
#include <iomanip>
#include <stdexcept>

struct Batch {
    struct Result {
        size_t done=0,failed=0;
        std::string error;
    };
    std::atomic<size_t> completed=0;
    std::atomic<bool> cancel=false;

    // One image at a time. No GTK objects cross the thread boundary.
    // The current photo is held read-only by the editor for this entire job.
    Result run(const std::vector<std::filesystem::path>& files,const Session& current,
               const std::filesystem::path& dir,const dd::ExportOptions& options,bool match) {
        Result result;
        for(size_t i=0;i<files.size() && !cancel.load();++i) {
            try {
                const auto& path=files[i];
                std::optional<Session> loaded;
                if(path!=current.source) loaded=open_photo(path,&current);
                const Session& photo=loaded?*loaded:current;
                if(match && (photo.edits.process!=current.edits.process || photo.edits.v3!=current.edits.v3 || photo.edits.modern!=current.edits.modern))
                    throw std::runtime_error("顯影版本不同");
                auto edits=match?apply_look(current.edits,photo.edits):photo.edits;
                std::ostringstream name;
                name<<std::setfill('0')<<std::setw(4)<<i+1<<'-'<<path.stem().string()
                    <<(options.format==dd::Format::jpeg?".jpg":".tif");
                if(options.format==dd::Format::tiff32 && (!edits.modern || !edits.v3))
                    throw std::runtime_error("請先升級此照片的顯影版本");
                dd::export_image(photo.original,edits,dir/name.str(),options);
                ++result.done;
            } catch(const std::exception& err) {
                ++result.failed;
                if(result.error.empty()) result.error=std::to_string(i+1)+" · "+err.what();
            }
            completed=i+1;
        }
        return result;
    }
};
