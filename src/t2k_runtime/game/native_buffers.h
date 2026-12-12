#pragma once
#include "photon_field.h"
#include "text_renderer.h"
#include "gpu_framebuffer.h"
#include <array>
#include <memory>

namespace tempest2000 {
struct FeedbackWalk;
// Each original pixel owns a square of display samples. RAM is the backing
// store for cells that have only received original-format writes.
class NativeBuffers {
    struct Surface {
        unsigned used=0;
        std::vector<uint8_t> occupied;
        std::shared_ptr<std::vector<uint32_t>> samples;
        explicit Surface(unsigned scale):occupied(384*280),samples(std::make_shared<std::vector<uint32_t>>(384*280*scale*scale)){}
    };
    struct Page { PhotonField pending; std::shared_ptr<Surface> surface; std::shared_ptr<RasterPage> gpu; std::vector<PageRect> erased; std::shared_ptr<RasterText> text; };
    std::array<Page,3> pages_;
    unsigned scale_;
    PhotonField queued_;
    GameAddress queued_page_=0;
    void prepare_page(Page&,bool writing);
    void resolve(const GameMemory&,unsigned page);
    void merge(const GameMemory&,GameAddress,const TriangleTile&,const uint32_t*,size_t);
    static void discard_cells(Page&,unsigned first,unsigned last);
    void invalidate(Page&,unsigned first,unsigned last);
    void render_cpu_field(const GameMemory&,GameAddress,PhotonField&,float horizontal);
    void render(const GameMemory&,GameAddress,PhotonField&);
    Page* page(GameAddress address);
    Surface& writable(Page&);
    uint32_t* cell(GameMemory&,GameAddress,Page&,unsigned);
public:
    TriangleRasterizer* triangle_renderer=nullptr;
    bool gpu_pages=false;
    bool score_sprite_feed=false;
    unsigned side_margin=0;
    unsigned feedback_margin()const;
    void set_side_margin(unsigned);
    void extend_line(GameAddress data,int first_x,unsigned start_pixel,unsigned bitmap_width,unsigned margin,std::span<GameAddress> line) const;
    bool stars=true,web=true,solid_models=true;
    explicit NativeBuffers(unsigned scale):scale_(scale){}
    PhotonField* select(GameAddress,bool solid=false);
    static unsigned duel_center_x(const GameMemory&,bool right);
    bool draw_blade(GameMemory&,GameAddress,const HeatedBlade&);
    bool draw_shot(GameMemory&,GameAddress,unsigned,float,float,float);
    bool ground_plane(GameMemory&,GameAddress,GameAddress,std::span<const GroundRow>,unsigned,bool);
    void end_text(GameAddress);
    // Snapshots cannot finish a text mapping still owned by the live page.
    void forget_open_text(){for(auto& page:pages_)page.text.reset();}
    TextSurface text_surface(GameMemory&,GameAddress);
    void resolve_all(const GameMemory&);
    bool scan_gpu(std::span<const uint16_t>,std::span<const GameAddress>,unsigned,FrameImage&,std::span<const uint32_t> mixed={});
    // (collection) scan_gpu's working buffers, kept between pictures; a copy of the buffers (made each picture) gets
    // empty ones, not a copy of these.
    struct ScanScratch{
        std::vector<uint32_t> map;std::array<std::vector<uint8_t>,3> overwritten;
        std::array<std::vector<uint32_t>,3> extras,descriptors;   // per band of rows
        ScanScratch()=default;ScanScratch(const ScanScratch&){}ScanScratch& operator=(const ScanScratch&){return *this;}
        ScanScratch(ScanScratch&&)=default;ScanScratch& operator=(ScanScratch&&)=default;
    } scan_scratch_;
    void clear(GameAddress,unsigned rows=280);
    void written(GameAddress,uint32_t);
    void readable(const GameMemory&,GameAddress,uint32_t);
    void flush(GameMemory&,GameAddress);
    void finish_job(GameMemory&,GameAddress,bool more_faces=false);
    void finish_queued(const GameMemory&);
    bool queued_at(GameAddress address,uint32_t n)const{
        return queued_page_ && address<queued_page_+384*280*2 && uint64_t(address)+n>queued_page_;
    }
    bool transfer(GameMemory&,GameAddress src,GameAddress dst,bool transparent=false);
    bool affine(GameMemory&,GameAddress src,GameAddress dst,unsigned width,unsigned height,unsigned dx,unsigned dy,
                const FeedbackWalk&,int delta);
    bool detailed(GameAddress address) const;
    bool scan_row_detail(GameAddress address,unsigned count,std::span<const uint8_t>& occupied)const;
    unsigned scale() const {return scale_;}
    void resize(unsigned scale);
    void export_picture(const GameMemory&,GameAddress,unsigned rows,FrameImage&,bool wide=false);
    void store_picture(GameAddress,unsigned rows,const FrameImage&);
    // (collection) composite() with these arguments only appends to `mixed` (no page read back): the scan may run it
    // from several threads at once, each with its own `mixed`
    bool composite_is_local(GameAddress behind,uint16_t backdrop,GameAddress source,bool transparent,bool offset,
                            std::span<const uint32_t> mixed)const;
    GameAddress composite(GameAddress behind,uint16_t backdrop,GameAddress source,uint16_t colour,
                          bool transparent,bool offset,bool reflected,std::vector<uint32_t>& mixed,const GameMemory* memory=nullptr);
    void scan(std::span<const uint16_t>,std::span<const GameAddress>,unsigned width,FrameImage&,
              std::span<const uint32_t> mixed={}) const;
private:
    uint32_t sample(GameAddress,uint32_t colour,unsigned x,unsigned y,std::span<const uint32_t>) const;
};
}
