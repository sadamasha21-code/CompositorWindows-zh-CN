// PSD v1, RGB 8-bit. Adobe Photoshop File Formats Specification:
// https://www.adobe.com/devnet-apps/photoshop/fileformatashtml/
#include "PsdWriter.h"
#include "PsdTypeWriter.h"
#include "graphics/MaskSampling.h"
#include "graphics/Downsample.h"
#include "graphics/SamplingSource.h"
#include "effects/Adjustments.h"
#include <QColorSpace>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QtEndian>
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace compositor::imaging {
namespace {
using Cancel = std::function<bool()>;
void poll(const Cancel& fn) {
    if(fn && fn()) throw std::runtime_error("已取消保存分层 PSD。");
}
[[noreturn]] void fail(const QString& message) { throw std::runtime_error(message.toUtf8().constData()); }
void writeBytes(QIODevice& device,const char* bytes,qint64 count) {
    if(count && device.write(bytes,count)!=count) fail("无法写入 PSD 数据，请检查磁盘空间。" + device.errorString());
}
struct Output {
    QSaveFile& file;
    static constexpr qint64 maxSize=0x7fffffff;
    qint64 pos()const {return file.pos();}
    void seek(qint64 position) {
        if(!file.seek(position))fail("无法定位 PSD 数据。" + file.errorString());
    }
    void raw(const char* data,qint64 size) {
        if(size<0 || size>maxSize-pos())fail("分层文件超过 PSD 的 2 GB 限制。请缩小画布或合并部分图层。");
        writeBytes(file,data,size);
    }
    void raw(const QByteArray& data){raw(data.constData(),data.size());}
    void key(const char* key){raw(key,4);}
    void byte(int v){const char x=char(v);raw(&x,1);}
    void word(int v){quint16 x=qToBigEndian(quint16(v));raw(reinterpret_cast<const char*>(&x),2);}
    void num(qint64 v){quint32 x=qToBigEndian(quint32(v));raw(reinterpret_cast<const char*>(&x),4);}
    void pad(qint64 start,int n=2){while((pos()-start)%n)byte(0);}
    qint64 placeholder(){const auto at=pos();num(0);return at;}
    void patch(qint64 at,qint64 value){const auto end=pos();seek(at);num(value);seek(end);}
    void finish(qint64 at){patch(at,pos()-at-4);}
    void tag(const char* name,const QByteArray& value){
        key("8BIM");key(name);num(value.size());raw(value);if(value.size()&1)byte(0);
    }
};
struct Data : QByteArray {
    void word(int v){quint16 x=qToBigEndian(quint16(v));append(reinterpret_cast<const char*>(&x),2);}
    void num(qint64 v){quint32 x=qToBigEndian(quint32(v));append(reinterpret_cast<const char*>(&x),4);}
    void real(double v){num(std::bit_cast<quint32>(float(v)));}
    void unicode(const QString& value){num(value.size());for(auto c:value)word(c.unicode());}
    void pad(){while(size()%4)append(char(0));}
};
void resources(Output& out,const Document& doc){
    const auto size=out.placeholder();
    auto resource=[&](int id,const QByteArray& bytes){
        out.key("8BIM");out.word(id);out.word(0);out.num(bytes.size());out.raw(bytes);if(bytes.size()&1)out.byte(0);
    };
    Data dpi;
    for(int i=0;i<2;++i){dpi.num(std::llround(doc.resolution*65536));dpi.word(1);dpi.word(1);}
    resource(1005,dpi);
    const auto profile=QColorSpace(QColorSpace::SRgb).iccProfile();
    if(!profile.isEmpty())resource(1039,profile);
    if(!doc.guides.empty()){
        Data guides;guides.num(1);guides.num(576);guides.num(576);
        guides.num(doc.guides.size());
        for(const auto& guide:doc.guides){guides.num(std::llround(guide.position*32));guides.append(char(guide.horizontal));}
        resource(1032,guides);
    }
    Data version;version.num(1);version.append(char(1));
    version.unicode("Compositor Windows");version.unicode("Compositor Windows");version.num(1);
    resource(1057,version);
    out.finish(size);
}
struct Rect {
    int x=0,y=0,w=0,h=0;
    void write(Output& out)const{out.num(y);out.num(x);out.num(y+h);out.num(x+w);}
};
Rect bounds(const Transform& t,int padding,const Document& doc,QStringList& notes){
    double x0=1e12,y0=1e12,x1=-1e12,y1=-1e12;
    for(const Point unit:std::array<Point,4>{{{0,0},{0,1},{1,0},{1,1}}}){
        const auto p=t.fromUnit(unit);
        x0=std::min(x0,p.x);x1=std::max(x1,p.x);y0=std::min(y0,p.y);y1=std::max(y1,p.y);
    }
    int left=int(std::floor(x0+1e-8))-padding,top=int(std::floor(y0+1e-8))-padding;
    int right=int(std::ceil(x1-1e-8))+padding,bot=int(std::ceil(y1-1e-8))+padding;
    if(right-left>30000||bot-top>30000||qint64(right-left)*(bot-top)>qint64(maxRasterPixels)){
        left=std::max(left,0);top=std::max(top,0);right=std::min(right,doc.width);bot=std::min(bot,doc.height);
        notes<<"超大图层或蒙版只保留画布范围内的像素。";
        if(right<=left||bot<=top)fail("图层超出 PSD 尺寸限制且完全位于画布外，请先移动或缩小该图层。");
    }
    return {left,top,std::max(1,right-left),std::max(1,bot-top)};
}
constexpr std::array<const char*,24> modes{
    "norm","mul ","scrn","over","dark","lite","diff","div ","idiv","hue ","sat ","colr",
    "lum ","lbrn","lddg","sLit","hLit","vLit","lLit","pLit","hMix","smud","fsub","fdiv"
};
static_assert(modes.size()==blendNames.size());
struct Record {
    const Layer* layer=nullptr;
    int section=0;
    bool clip=false,flattenAdjustment=false;
    Rect box,mask;
    Transform maskPlacement;
    int exterior=0;
    std::array<qint64,5> lengths{};
    const char* adjustmentKey=nullptr;
    Data adjustment;
    bool hasMask()const{return section!=3&&layer->mask.has_value();}
};
// These simple, versioned Photoshop adjustment blocks remain live, with their
// own layer opacity and masks. Other algorithms need a rendered appearance.
void adjustmentData(Record& rec){
    auto o=QJsonDocument::fromJson(QByteArray::fromStdString(rec.layer->adjustmentJson)).object();
    const QString kind=o["kind"].toString();
    auto& data=rec.adjustment;
    if(kind=="Invert"){rec.adjustmentKey="nvrt";}
    else if(kind=="Exposure"){
        auto e=o["exposureSettings"].toObject();
        rec.adjustmentKey="expA";data.word(1);
        data.real(e["exposure"].toDouble());data.real(e["offset"].toDouble());data.real(e["gamma"].toDouble(1));data.pad();
    }else if(kind=="Levels"){
        const auto ranges=o["levels"].toObject()["ranges"].toArray();
        if(ranges.size()!=4)return;
        rec.adjustmentKey="levl";data.word(2);
        for(int i=0;i<29;++i){
            const auto r=i<4?ranges[i].toObject():QJsonObject{};
            data.word(qRound(r["black"].toDouble()));data.word(qRound(r["white"].toDouble(255)));
            data.word(qRound(r["outputBlack"].toDouble()));data.word(qRound(r["outputWhite"].toDouble(255)));
            data.word(qRound(r["gamma"].toDouble(1)*100));
        }
    }
}

std::vector<Record> plan(const Document& doc,QStringList& notes){
    std::unordered_map<std::string,std::vector<const Layer*>> tree;
    for(const auto& l:doc.layers)tree[l.parentId].push_back(&l);
    std::vector<Record> records;
    // Photoshop stores layers bottom to top. A folder's lower boundary comes
    // first, then its children, then the named folder with its own mask.
    auto walk=[&](auto&& self,const std::string& parent)->void{
        auto found=tree.find(parent);if(found==tree.end())return;
        const Layer* base=nullptr;
        for(const Layer* layer:found->second){
            const auto& l=*layer;
            Record r;r.layer=layer;
            if(l.group){
                r.section=3;records.push_back(r);
                self(self,l.id);r.section=1;base=nullptr;
            }else{
                r.clip=base&&!l.maskSourceId.empty()&&base->id==l.maskSourceId;
                if(!r.clip){
                    if(!l.maskSourceId.empty())notes<<"不相邻或跨组的剪贴关系已写入像素透明度。";
                    base=l.maskSourceId.empty()&&l.adjustmentJson.empty()?layer:nullptr;
                }
                if(!l.adjustmentJson.empty()){
                    adjustmentData(r);
                    if(!r.adjustmentKey){
                        r.flattenAdjustment=true;
                        r.box={0,0,doc.width,doc.height};
                        notes<<"部分调整已按下方图层的当前外观转成像素层，修改底图后不会自动重算。";
                    }
                }else if(l.raster){
                    int pad=0;
                    if(l.effects.active()){
                        const auto& e=l.effects;
                        const double radius=std::max({e.dropShadow.enabled?e.dropShadow.distance+e.dropShadow.size*3:0.,
                            e.outerGlow.enabled?e.outerGlow.size*3:0.,e.stroke.enabled?e.stroke.size:0.});
                        pad=int(std::ceil(std::clamp(radius,0.,30000.)));
                        notes<<"图层样式已渲染到本层像素中，修改文字或蒙版后外观可能变化。";
                    }
                    r.box=bounds(l.transform,pad,doc,notes);
                }
                if(l.deep||doc.cmykProfile)notes<<"PSD 使用 8 位 sRGB，原有高位深、HDR 或 CMYK 信息不保留。";
                if(l.animation)notes<<"动画仅保存当前帧。";
                if(!l.shapeJson.empty())notes<<"矢量形状已转为独立像素图层。";
            }
            if(r.hasMask()){
                const auto& m=*l.mask;
                const bool placed=m.placement.has_value()&&!l.group&&l.adjustmentJson.empty();
                r.maskPlacement=placed?*m.placement:l.transform;
                r.mask=bounds(r.maskPlacement,0,doc,notes);
                r.exterior=placed?graphics::cachedMaskBackground(m.raster):0;
            }
            records.push_back(std::move(r));
        }
    };
    walk(walk,{});
    if(records.size()>32767)fail("图层和图层组过多，无法写入 PSD。");
    return records;
}
constexpr std::array<int,5> channelId{-1,0,1,2,-2};
void recordHeader(Output& out,Record& r,int id,double dpi,QStringList& notes,int& textIndex){
    const auto& l=*r.layer;
    const bool divider=r.section==3;
    r.box.write(out);
    const int count=r.hasMask()?5:4;
    out.word(count);
    for(int i=0;i<count;++i){out.word(channelId[i]);r.lengths[i]=out.placeholder();}
    out.key("8BIM");out.key(modes.at(size_t(l.blend)));
    out.byte(divider?255:qRound(255*l.opacity));out.byte(r.clip?1:0);
    out.byte(8|((r.section||r.adjustmentKey)?16:0)|((!divider&&!l.visible)?2:0));out.byte(0);
    const auto extra=out.placeholder();
    if(r.hasMask()){
        out.num(20);r.mask.write(out);out.byte(r.exterior);
        // Photoshop uses absolute positions for both. Bit 0 is set for an unlinked mask.
        out.byte((l.mask->linked?0:1)|(l.mask->enabled?0:2));out.word(0);
    }else out.num(0);
    out.num(0); // default blend ranges
    const QString name=divider?QStringLiteral("</Layer group>"):QString::fromStdString(l.name);
    QByteArray ascii=name.left(255).toLatin1();
    for(char& c:ascii)if(uchar(c)<32||uchar(c)>126)c='?';
    const auto start=out.pos();out.byte(int(ascii.size()));out.raw(ascii);out.pad(start,4);
    Data unicode;unicode.unicode(name);unicode.pad();out.tag("luni",unicode);
    Data layerId;layerId.num(id);out.tag("lyid",layerId);
    if(r.section){
        Data group;group.num(r.section);
        if(!divider)group.append("8BIMpass",8);
        out.tag("lsct",group);
    }
    if(r.adjustmentKey)out.tag(r.adjustmentKey,r.adjustment);
    if(l.text&&!r.section){
        const auto& b=r.box;
        const auto type=photoshopTypeData(l,dpi,b.x,b.y,b.x+b.w,b.y+b.h,textIndex);
        if(!type.isEmpty()){out.tag("TySh",type);++textIndex;}
        else notes<<"部分文字缺少可转换的排版信息，已保留为像素图层。";
    }
    out.finish(extra);
}

// PackBits restarts for every scanline. Spool large planes so the four channel
// streams can be emitted in PSD order with just one render pass per strip.
struct Plane {
    QByteArray row,table,bytes;
    std::unique_ptr<QTemporaryFile> spool;
    qint64 total=0;
    void init(int width,int height){row.resize(width);table.reserve(2*height);}
    void closeRow(){
        const auto begin=bytes.size();
        const int n=int(row.size());const char* src=row.constData();
        for(int i=0;i<n;){
            const int start=i;
            if(i+2<n&&src[i]==src[i+1]&&src[i]==src[i+2]){
                i+=3;while(i<n&&i-start<128&&src[i]==src[start])++i;
                bytes.append(char(257-(i-start)));bytes.append(src[start]);
            }else{
                ++i;
                while(i<n&&i-start<128){
                    if(i+2<n&&src[i]==src[i+1]&&src[i]==src[i+2])break;
                    ++i;
                }
                bytes.append(char(i-start-1));bytes.append(src+start,i-start);
            }
        }
        const auto size=bytes.size()-begin;
        if(size>65535)fail("PSD 行数据过长。");
        table.append(char(size>>8));table.append(char(size&255));total+=size;
        if(bytes.size()>=4*1024*1024){
            if(!spool){
                spool=std::make_unique<QTemporaryFile>();
                if(!spool->open())fail("无法写入 PSD 临时文件。" + spool->errorString());
            }
            writeBytes(*spool,bytes.constData(),bytes.size());bytes.clear();
        }
    }
    void emitData(Output& out,const Cancel& cancel){
        if(spool){
            if(!spool->seek(0))fail("无法读取 PSD 临时文件。");
            auto remaining=total-bytes.size();
            while(remaining>0){
                poll(cancel);auto chunk=spool->read(std::min<qint64>(remaining,1024*1024));
                if(chunk.isEmpty())fail("读取 PSD 临时文件失败。");
                out.raw(chunk);remaining-=chunk.size();
            }
        }
        out.raw(bytes);
    }
    void writeChannel(Output& out,qint64 at,const Cancel& cancel){
        out.patch(at,2+table.size()+total);
        out.word(table.isEmpty()?0:1);out.raw(table);emitData(out,cancel);
    }
};

void writeMask(Output& out,const Record& rec,const Cancel& cancel){
    const auto& src=rec.layer->mask->raster;
    const auto& t=rec.maskPlacement;
    const auto& b=rec.mask;
    const auto exterior=uint8_t(rec.exterior);
    std::shared_ptr<const graphics::ReducedSource> reduced;
    if(t.sampling!=Transform::Sampling::Nearest){
        const int level=graphics::DownsampleCache::levelFor(t.width/src->width);
        if(level)reduced=graphics::ReducedSourceCache::shared().resolve(graphics::samplingSource(src),level);
    }
    Plane plane;plane.init(b.w,b.h);
    for(int y=0;y<b.h;++y){
        poll(cancel);
        char* dest=plane.row.data();
        for(int x=0;x<b.w;++x){
            const auto u=t.toUnit({b.x+x+.5,b.y+y+.5});
            const double v=reduced?reduced->sampleGray(u,t.sampling,exterior):graphics::sampleMask(*src,u,t.sampling,exterior);
            dest[x]=char(std::clamp(qRound(v*255),0,255));
        }
        plane.closeRow();
    }
    plane.writeChannel(out,rec.lengths[4],cancel);
}

Document layerDocument(const Document& original,const Record& rec,const std::vector<Record>& records){
    Document d;d.id=original.id;d.width=original.width;d.height=original.height;d.resolution=original.resolution;
    const Layer& l=*rec.layer;
    const bool bakeClip=!rec.clip&&!l.maskSourceId.empty();
    if(rec.flattenAdjustment){
        std::unordered_set<std::string> wanted;
        for(const auto& item:records){
            if(&item==&rec)break;
            wanted.insert(item.layer->id);
        }
        for(auto& src:original.layers)if(wanted.contains(src.id)||src.group)d.layers.push_back(src);
        for(auto& src:d.layers)if(!wanted.contains(src.maskSourceId))src.maskSourceId.clear();
        // Let the enclosing folders apply their own masks/opacity in Photoshop.
        auto parent=l.parentId;
        while(!parent.empty()){
            for(auto& src:d.layers)if(src.id==parent){
                src.mask.reset();src.opacity=1.;src.visible=true;parent=src.parentId;break;
            }
        }
    }else if(bakeClip){
        std::string id=l.maskSourceId;
        while(!id.empty()){
            auto it=std::find_if(original.layers.begin(),original.layers.end(),[&](const Layer& a){return a.id==id;});
            if(it==original.layers.end())fail("剪贴图层引用无效。");
            d.layers.push_back(*it);auto& source=d.layers.back();
            source.parentId.clear();source.visible=false;
            id=source.maskSourceId;
        }
    }
    d.layers.push_back(l);auto& copy=d.layers.back();
    copy.mask.reset();copy.visible=true;copy.opacity=1;copy.blend=Blend::Normal;
    if(!rec.flattenAdjustment)copy.parentId.clear();
    if(!bakeClip||rec.flattenAdjustment)copy.maskSourceId.clear();
    return d;
}

// The renderer uses premultiplied RGBA. PSD layers use straight colors, but
// the compatibility composite stores RGB over white plus a separate alpha.
void pixels(Output& out,const Document& original,const Record* rec,const std::vector<Record>& records,const Cancel& cancel){
    const bool merged=!rec;
    const Rect b=merged?Rect{0,0,original.width,original.height}:rec->box;
    std::array<Plane,4> channels;
    if(b.w&&b.h){
        std::shared_ptr<const Raster> direct;
        if(rec){
            const auto& l=*rec->layer;const auto& t=l.transform;
            if(l.raster&&!l.effects.active()&&(l.maskSourceId.empty()||rec->clip)&&
                !t.flipX&&!t.flipY&&t.rotation==0&&t.x==b.x&&t.y==b.y&&t.width==b.w&&t.height==b.h&&
                l.raster->width==b.w&&l.raster->height==b.h)direct=l.raster;
        }
        Document scratch;
        if(rec&&!direct)scratch=layerDocument(original,*rec,records);
        const Document& d=merged?original:scratch;
        SoftwareRenderer renderer;
        const int margin=direct?0:effects::adjustmentStackPadding(d);
        const int stripe=std::min(512,std::max(1,1048576/b.w));
        for(auto& channel:channels)channel.init(b.w,b.h);
        const bool hdr=merged&&std::any_of(d.layers.begin(),d.layers.end(),[](const Layer& l){return l.deep&&l.deep->isHdr();});
        for(int y0=0;y0<b.h;y0+=stripe){
            poll(cancel);
            const int rows=std::min(stripe,b.h-y0);
            std::shared_ptr<const Raster> frame=direct;
            if(!frame){
                if(hdr)frame=rasterFromDeep(*renderer.renderDeep(d,b.x,b.y+y0,b.w,rows,cancel));
                else if(b.w+2*margin<=30000)frame=renderer.renderScaled(d,b.x,b.y+y0,b.w,rows,1.,cancel);
                else fail("调整效果所需的边缘范围超出了渲染限制，请先缩小画布。");
            }
            for(int row=0;row<rows;++row){
                poll(cancel);
                const int y=direct?y0+row:row;
                char* a=channels[0].row.data();char* r=channels[1].row.data();
                char* g=channels[2].row.data();char* blue=channels[3].row.data();
                for(int x=0;x<b.w;++x){
                    const auto p=frame->pixel(x,y);
                    const auto channel=[&](int v)->char{
                        if(p.a==255)return char(v);
                        if(merged)return char(std::min(255,255-int(p.a)+v));
                        return p.a?char(std::min(255,(v*255+p.a/2)/p.a)):char(0);
                    };
                    a[x]=char(p.a);r[x]=channel(p.r);g[x]=channel(p.g);blue[x]=channel(p.b);
                }
                for(auto& channel:channels)channel.closeRow();
            }
        }
    }
    if(merged){
        out.word(1);
        for(int i:{1,2,3,0})out.raw(channels[i].table);
        for(int i:{1,2,3,0})channels[i].emitData(out,cancel);
    }else{
        for(size_t i=0;i<channels.size();++i)channels[i].writeChannel(out,rec->lengths[i],cancel);
        if(rec->hasMask())writeMask(out,*rec,cancel);
    }
}
} // namespace

QStringList writeLayeredPsd(const Document& doc,const QString& path,const Cancel& cancelled){
    poll(cancelled);validateDocument(doc);
    if(!path.endsWith(".psd",Qt::CaseInsensitive))fail("请使用 .psd 文件扩展名。");
    if(doc.layers.empty())fail("没有可保存的图层。请先新建图层。");
    if(quint64(doc.width)*doc.height>maxRasterPixels)fail("画布超过一亿像素，请缩小画布后再保存 PSD。");
    QStringList notes;auto records=plan(doc,notes);
    QSaveFile file(path);file.setDirectWriteFallback(false);
    if(!file.open(QIODevice::WriteOnly))fail("无法创建 PSD，请检查文件夹写入权限。" + file.errorString());
    Output out{file};
    out.key("8BPS");out.word(1);out.num(0);out.word(0);
    out.word(4);out.num(doc.height);out.num(doc.width);out.word(8);out.word(3);
    out.num(0);
    resources(out,doc);
    const auto section=out.placeholder(),info=out.placeholder();
    out.word(-int(records.size()));
    int id=0,textIndex=0;
    for(auto& rec:records){
        poll(cancelled);recordHeader(out,rec,++id,doc.resolution,notes,textIndex);
    }
    for(const auto& rec:records){
        poll(cancelled);pixels(out,doc,&rec,records,cancelled);
    }
    out.pad(info+4,4);out.finish(info);out.num(0);out.finish(section);
    pixels(out,doc,nullptr,records,cancelled);
    notes.removeDuplicates();
    poll(cancelled);
    if(!file.commit())fail("无法完成 PSD 保存，请检查磁盘空间或关闭占用目标文件的程序。" + file.errorString());
    return notes;
}
} // namespace compositor::imaging

