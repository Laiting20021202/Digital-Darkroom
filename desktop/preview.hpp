#pragma once
#include "view.hpp"
#include <condition_variable>
#include <mutex>
#include <utility>
#include <optional>
#include <atomic>

// A single consumer owns the cache. A new request replaces unstarted work.
// The UI drains the worker before replacing any borrowed Session storage.
class Preview {
public:
    struct Job {
        const dd::Image* source{};
        dd::Edits edits, baseline;
        int x=0,y=0,w=0,h=0;
        bool clipping=false,compare=false;
        const dd::Image* meter{};
        bool preview_sdr=false;
        bool operator==(const Job&) const = default;
    };
    struct Result {
        Frame after, before;
        dd::HdrHistogram levels{};
        std::exception_ptr error;
    };
private:
    std::mutex mu;
    std::condition_variable cv;
    std::atomic<unsigned long> serial{0};
    std::optional<Job> next;
    std::optional<Result> ready;
    bool running=false,closing=false;
    std::optional<Job> cached;
    std::vector<float> scene;
    std::thread thread;

    // Keep spatial work only. Changes to global tone controls reuse it.
    static Job spatial(const Job& j) {
        Job key=j;
        auto& e=key.edits;
        e.exposure=e.contrast=e.highlights=e.shadows=e.whites=e.blacks=0;
        e.saturation=e.vibrance=0;
        e.curves={}; e.points={}; e.splits=dd::Edits{}.splits; e.parametric={}; e.hsl={}; e.grades={};
        e.blend=e.balance=0; e.monochrome=false;
        key.clipping=key.compare=false; key.baseline={};
        return key;
    }
    void develop(const Job& j,Result& result,unsigned long id) {
        auto key=spatial(j);
        auto count=size_t(j.w)*j.h;
        bool cacheable=j.edits.geometry.constrain && count<=1800000 && (j.source->raw || !j.edits.locals.empty() ||
            j.edits.texture || j.edits.clarity || j.edits.dehaze || j.edits.denoise ||
            j.edits.color_noise || j.edits.sharpening || j.edits.defringe || j.edits.shading);
        bool reuse=cacheable && cached && *cached==key;
        if(!reuse) {
            cached.reset();
            if(cacheable) { if(scene.capacity()<count*3) std::vector<float>(count*3).swap(scene); else scene.resize(count*3); }
            else std::vector<float>().swap(scene);
        }
        auto cancelled=[&]{return id!=serial.load(std::memory_order_relaxed);};
        auto edits=j.edits;
        if(j.preview_sdr) edits.hdr=false;
        result.after.develop(*j.source,edits,j.x,j.y,j.w,j.h,j.clipping,
            cacheable ? scene.data() : nullptr,reuse,cancelled);
        if(cancelled()) return;
        if(cacheable) cached=std::move(key);
        if(j.meter) {
            auto probe=dd::preview(*j.meter,320);
            if(cancelled()) return;
            result.levels=dd::hdr_histogram(probe,j.edits);
        }
        if(j.compare) result.before.develop(*j.source,j.baseline,j.x,j.y,j.w,j.h,false,nullptr,false,cancelled);
    }
    void loop() {
        std::unique_lock lk(mu);
        for(;;) {
            cv.wait(lk,[&]{return closing || next.has_value();});
            if(closing) return;
            auto job=std::move(*next);
            next.reset(); running=true;
            auto id=serial.load();
            lk.unlock();
            Result result;
            try { develop(job,result,id); }
            catch(...) { result.error=std::current_exception(); }
            lk.lock();
            if(id==serial) ready=std::move(result);
            running=false;
            cv.notify_all();
        }
    }
public:
    Preview():thread([this]{loop();}) {}
    ~Preview() {
        { std::lock_guard lk(mu); ++serial; closing=true; }
        cv.notify_all(); thread.join();
    }
    void submit(Job j) {
        std::lock_guard lk(mu);
        ++serial; next=std::move(j); ready.reset();
        cv.notify_one();
    }
    std::optional<Result> take() {
        std::lock_guard lk(mu);
        return std::exchange(ready,std::nullopt);
    }
    bool valid() {
        std::lock_guard lk(mu);
        return running || next || ready;
    }
    void drain() {
        std::unique_lock lk(mu);
        ++serial; next.reset(); ready.reset();
        cv.wait(lk,[&]{return !running;});
        cached.reset(); std::vector<float>().swap(scene);
    }
};
