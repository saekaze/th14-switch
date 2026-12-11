// Included near the end of game/ImageResample.cpp (scripts/apply_native.py),
// in namespace th11, so it shares that file's weight tables, channel layouts
// and validity checks.
//
// triangle_filtered(mirror=true) scatters every source pixel into its 2..3 x
// 2..3 destination pixels: p += float(wx*wy)*value, rounded per step, four
// scalar channels, one source pixel at a time. On the Switch that is ~170 ms
// for each half-resolution texture (title.anm has 41 of them).
//
// This computes the same sums: every destination pixel takes its source
// pixels in the same order (source row by source row, left to right inside a
// row), with the same weight float(wx*wy) and the same rounding of every
// multiply and add (float, or double rounded to float in high precision).
// It gathers per destination row instead of scattering per source pixel, the
// four channels go through one vector operation, and the destination rows are
// split across threads. Each destination column reads a fixed-width window of
// source columns; columns of the window that are not in its weight list get
// weight 0, and adding the resulting +0 leaves a non-negative sum unchanged.
//
// The final rounding u32(tp(double(tp(double(v)*mask))+.5)) (tp: toward zero
// to float) equals u32(double(v)*mask+.5) for every float v in [0,1] and every
// mask used here (checked exhaustively: 5.3e9 values, no difference).
// tests/resample_test.cpp compares the whole filter with the original on every
// half-resolution texture of a th14.dat.
namespace {
typedef float th14n_v4f __attribute__((vector_size(16)));
typedef double th14n_v2d __attribute__((vector_size(16)));
// Per destination pixel, its contributing source samples in source order.
struct GatherAxis {
    std::vector<u32> offset; // destination d: entries [offset[d], offset[d+1])
    std::vector<u32> source;
    std::vector<float> value;
    u32 span=0;              // widest source range one destination reads
};
GatherAxis gather_axis(const Weights& weights,u32 destinations){
    GatherAxis axis;axis.offset.assign(destinations+1,0);
    for(const auto& list:weights)for(const auto& w:list)if(w.destination<destinations)++axis.offset[w.destination+1];
    for(u32 d=0;d<destinations;++d)axis.offset[d+1]+=axis.offset[d];
    axis.source.resize(axis.offset[destinations]);axis.value.resize(axis.offset[destinations]);
    std::vector<u32> fill(axis.offset.begin(),axis.offset.end()-1);
    for(u32 s=0;s<weights.size();++s)for(const auto& w:weights[s]){
        if(w.destination>=destinations)continue;
        const u32 at=fill[w.destination]++;axis.source[at]=s;axis.value[at]=w.value;
    }
    for(u32 d=0;d<destinations;++d){
        const u32 a=axis.offset[d],b=axis.offset[d+1];
        if(b>a)axis.span=std::max(axis.span,axis.source[b-1]-axis.source[a]+1);
    }
    return axis;
}
// Destination column x reads source columns first[x] .. first[x]+taps-1 with
// weight[x*taps + i] (0 where the column does not contribute).
struct Window {u32 taps=1;std::vector<u32> first;std::vector<float> weight;};
Window window_axis(const GatherAxis& axis,u32 destinations){
    Window window;window.taps=std::max<u32>(axis.span,1);
    window.first.assign(destinations,0);window.weight.assign(size_t(destinations)*window.taps,0.f);
    for(u32 d=0;d<destinations;++d){
        const u32 a=axis.offset[d],b=axis.offset[d+1];if(a==b)continue;
        window.first[d]=axis.source[a];
        for(u32 k=a;k<b;++k)window.weight[size_t(d)*window.taps+(axis.source[k]-axis.source[a])]=axis.value[k];
    }
    return window;
}
template<u32 Taps,bool High>
void accumulate(th14n_v4f* sums,const th14n_v4f* row,const u32* first,const float* weights,u32 taps,float wy,u32 w){
    const u32 n=Taps?Taps:taps;
    for(u32 x=0;x<w;++x){
        th14n_v4f sum=sums[x];const th14n_v4f* from=row+first[x];const float* wx=weights+size_t(x)*n;
#pragma GCC unroll 8
        for(u32 j=0;j<n;++j){
            const float weight=wx[j]*wy;
            if(!High){
                const th14n_v4f product=th14n_v4f{weight,weight,weight,weight}*from[j];
                sum=product+sum;
            }else{
                const double c=weight;const th14n_v4f value=from[j];
                const th14n_v2d low=th14n_v2d{c,c}*th14n_v2d{double(value[0]),double(value[1])}+th14n_v2d{double(sum[0]),double(sum[1])};
                const th14n_v2d high=th14n_v2d{c,c}*th14n_v2d{double(value[2]),double(value[3])}+th14n_v2d{double(sum[2]),double(sum[3])};
                sum=th14n_v4f{float(low[0]),float(low[1]),float(high[0]),float(high[1])};
            }
        }
        sums[x]=sum;
    }
}
using AccumulateRow=void(*)(th14n_v4f*,const th14n_v4f*,const u32*,const float*,u32,float,u32);
template<bool High> AccumulateRow accumulate_for(u32 taps){
    switch(taps){
        case 1:return accumulate<1,High>;case 2:return accumulate<2,High>;case 3:return accumulate<3,High>;
        case 4:return accumulate<4,High>;case 5:return accumulate<5,High>;case 6:return accumulate<6,High>;
        default:return accumulate<0,High>;
    }
}
}
static bool th14n_triangle_mirror_fast(TextureImage& out,const ImageRect& d,const TextureImage& in,const ImageRect& s,bool high_precision){
    const auto ic=channels(in.format),oc=channels(out.format);if(!valid(out,d,oc)||!valid(in,s,ic))return false;
    const u32 w=d.right-d.left,h=d.bottom-d.top,sw=s.right-s.left,sh=s.bottom-s.top;if(u64(w)*h>0x1000000)return false;
    if(w==sw&&h==sh)return triangle_filtered(out,d,in,s,true,high_precision);
    const auto horizontal=weights(sw,w,true,high_precision),vertical=weights(sh,h,true,high_precision);
    // A weight list naming a destination outside the image would write
    // outside the original's buffer; leave such a case to the original.
    for(const auto& list:horizontal)for(const auto& e:list)if(e.destination>=w)return triangle_filtered(out,d,in,s,true,high_precision);
    for(const auto& list:vertical)for(const auto& e:list)if(e.destination>=h)return triangle_filtered(out,d,in,s,true,high_precision);
    const GatherAxis rows=gather_axis(vertical,h);
    const Window columns=window_axis(gather_axis(horizontal,w),w);
    const AccumulateRow accumulate_row=high_precision?accumulate_for<true>(columns.taps):accumulate_for<false>(columns.taps);
    float levels[4][256]{};for(u32 c=0;c<4;++c){const auto mask=ic.masks[c];if(!mask){levels[c][0]=1;continue;}const float unit=1.f/float(mask);for(u32 n=0;n<=mask;++n)levels[c][n]=float(n)*unit;}
    const u32 slots=std::max<u32>(rows.span,1)+1,stride=sw+columns.taps;
    th14n::parallel_ranges(h,16,[&](unsigned first,unsigned last){
        // Converted source rows, a ring of `slots` rows keyed by row number
        // (a destination row reads increasing rows at most `span` apart, and
        // the next destination row starts no earlier). Each row ends in
        // `taps` zero pixels for the windows that run past the last column.
        std::vector<th14n_v4f> cache(size_t(slots)*stride,th14n_v4f{0,0,0,0});std::vector<i64> tags(slots,-1);
        std::vector<th14n_v4f> sums(w);
        const auto source_row=[&](u32 y)->const th14n_v4f*{
            const u32 slot=y%slots;th14n_v4f* row=cache.data()+size_t(slot)*stride;
            if(tags[slot]==i64(y))return row;
            tags[slot]=i64(y);
            const u8* from=in.pixels.data()+size_t(s.top+y)*in.pitch+size_t(s.left)*ic.bytes;
            const auto convert=[&](auto bytes){
                constexpr u32 n=decltype(bytes)::value;
                for(u32 x=0;x<sw;++x){u32 packed=0;std::memcpy(&packed,from+x*n,n);
                    row[x]=th14n_v4f{levels[0][(packed>>ic.shifts[0])&ic.masks[0]],levels[1][(packed>>ic.shifts[1])&ic.masks[1]],
                                     levels[2][(packed>>ic.shifts[2])&ic.masks[2]],levels[3][(packed>>ic.shifts[3])&ic.masks[3]]};}
            };
            switch(ic.bytes){
                case 2:convert(std::integral_constant<u32,2>{});break;
                case 3:convert(std::integral_constant<u32,3>{});break;
                default:convert(std::integral_constant<u32,4>{});break;
            }
            return row;
        };
        const th14n_v4f zero={0,0,0,0},one={1,1,1,1};
        const th14n_v2d mask_low={double(oc.masks[0]),double(oc.masks[1])},mask_high={double(oc.masks[2]),double(oc.masks[3])},half={.5,.5};
        for(u32 y=first;y<last;++y){
            for(auto& v:sums)v=zero;
            for(u32 k=rows.offset[y];k<rows.offset[y+1];++k)
                accumulate_row(sums.data(),source_row(rows.source[k]),columns.first.data(),columns.weight.data(),columns.taps,rows.value[k],w);
            u8* to=out.pixels.data()+size_t(d.top+y)*out.pitch+size_t(d.left)*oc.bytes;
            const auto store=[&](auto bytes){
                constexpr u32 n=decltype(bytes)::value;
                for(u32 x=0;x<w;++x){
                    th14n_v4f v=sums[x];v=v<zero?zero:v;v=one<v?one:v; // std::clamp(v,0,1)
                    const th14n_v2d low=th14n_v2d{double(v[0]),double(v[1])}*mask_low+half,high=th14n_v2d{double(v[2]),double(v[3])}*mask_high+half;
                    const u32 packed=(std::min(u32(low[0]),oc.masks[0])<<oc.shifts[0])|(std::min(u32(low[1]),oc.masks[1])<<oc.shifts[1])|
                                     (std::min(u32(high[0]),oc.masks[2])<<oc.shifts[2])|(std::min(u32(high[1]),oc.masks[3])<<oc.shifts[3]);
                    std::memcpy(to+x*n,&packed,n);
                }
            };
            switch(oc.bytes){
                case 2:store(std::integral_constant<u32,2>{});break;
                case 3:store(std::integral_constant<u32,3>{});break;
                default:store(std::integral_constant<u32,4>{});break;
            }
        }
    });
    return true;
}
bool th14n_resample_reference=false;
