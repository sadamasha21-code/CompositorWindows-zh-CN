#include "PsdTypeWriter.h"
#include "text/TextStyle.h"
#include <QString>
#include <QtEndian>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <numbers>
#include <string_view>

namespace compositor::imaging {
namespace {
using Microsoft::WRL::ComPtr;
using Bytes = QByteArray;

// The Adobe Type Tool Object Setting has two big-endian descriptors. An ID
// encoded with length zero is a four-character OSType, not an empty string.
struct TypeBlock {
    Bytes bytes;
    template<class T> void number(T n) {
        const auto big = qToBigEndian(n);
        bytes.append(reinterpret_cast<const char*>(&big), sizeof(big));
    }
    void word(quint16 n) { number(n); }
    void integer(quint32 n) { number(n); }
    void real(double n) { number(std::bit_cast<quint64>(n)); }
    void unicode(const QString& s) {
        integer(quint32(s.size()) + 1);
        for (auto unit : s) word(unit.unicode());
        word(0);
    }
    void id(std::string_view value) {
        integer(value.size() == 4 && value != "warp" ? 0 : quint32(value.size()));
        bytes.append(value.data(), qsizetype(value.size()));
    }
    void descriptor(const char* kind, int fields) {
        unicode({}); id(kind); integer(fields);
    }
    void key(const char* name, const char* type) { id(name); bytes.append(type, 4); }
    void enumeration(const char* name, const char* type, const char* value) {
        key(name, "enum"); id(type); id(value);
    }
    void rect(const char* name, const char* kind, double x, double y, double r, double b) {
        key(name, "Objc");
        descriptor(kind, 4);
        auto side = [&](const char* label, double value) {
            key(label,"UntF"); bytes.append("#Pxl",4); real(value);
        };
        side("Left",x); side("Top ",y); side("Rght",r); side("Btom",b);
    }
};

// EngineData has a PostScript-like grammar. Escape both bytes of each UTF-16
// code unit, including '(', ')' or '\' that occur inside non-ASCII codepoints.
Bytes literal(const QString& s) {
    Bytes out("(\xfe\xff");
    auto appendByte = [&](char c) {
        if (c == '(' || c == ')' || c == '\\') out.append('\\');
        out.append(c);
    };
    for (auto c : s) { appendByte(char(c.unicode() >> 8)); appendByte(char(c.unicode() & 255)); }
    return out.append(')');
}
Bytes decimal(double value) {
    auto result = Bytes::number(value,'f',6);
    while (result.endsWith('0') && !result.endsWith(".0")) result.chop(1);
    return result;
}
struct Face {
    QString name;
    int type{};
};
QString fontString(IDWriteLocalizedStrings* names, UINT32 index) {
    UINT32 n{};
    if (FAILED(names->GetStringLength(index,&n)) || n > 1024) return {};
    std::wstring buffer(n+1,0);
    if (FAILED(names->GetString(index,buffer.data(),n+1))) return {};
    return QString::fromWCharArray(buffer.data(),n);
}
Face resolve(IDWriteFontCollection* fonts, const QString& family, const QString& style) {
    // Keep the name of an unavailable font so another machine can resolve it.
    const Face fallback{family,0};
    UINT32 index{}; BOOL found{};
    if (!fonts || FAILED(fonts->FindFamilyName(family.toStdWString().c_str(), &index,&found)) || !found) return fallback;
    ComPtr<IDWriteFontFamily> group;
    if (FAILED(fonts->GetFontFamily(index,&group))) return fallback;
    ComPtr<IDWriteFont> face;
    for (UINT32 i=0; i<group->GetFontCount() && !face; ++i) {
        ComPtr<IDWriteFont> candidate;
        ComPtr<IDWriteLocalizedStrings> names;
        if (FAILED(group->GetFont(i,&candidate)) || candidate->GetSimulations()!=DWRITE_FONT_SIMULATIONS_NONE ||
            FAILED(candidate->GetFaceNames(&names))) continue;
        for (UINT32 j=0; j<names->GetCount(); ++j) {
            if (fontString(names.Get(),j).compare(style,Qt::CaseInsensitive)==0) { face=candidate; break; }
        }
    }
    if (!face) {
        const auto weight=style.contains("Bold",Qt::CaseInsensitive)?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_NORMAL;
        const auto slant=style.contains("Italic",Qt::CaseInsensitive)?DWRITE_FONT_STYLE_ITALIC:DWRITE_FONT_STYLE_NORMAL;
        if (FAILED(group->GetFirstMatchingFont(weight,DWRITE_FONT_STRETCH_NORMAL,slant,&face))) return fallback;
    }
    ComPtr<IDWriteLocalizedStrings> names;
    if (!face || FAILED(face->GetInformationalStrings(DWRITE_INFORMATIONAL_STRING_POSTSCRIPT_NAME,&names,&found)) ||
        !found || !names) return fallback;
    const auto name=fontString(names.Get(),0);
    if (name.isEmpty()) return fallback;
    ComPtr<IDWriteFontFace> data;
    int type=0;
    if (SUCCEEDED(face->CreateFontFace(&data)) && data) {
        if (data->GetType()==DWRITE_FONT_FACE_TYPE_TRUETYPE || data->GetType()==DWRITE_FONT_FACE_TYPE_TRUETYPE_COLLECTION) type=1;
    }
    return {name,type};
}
struct Fonts {
    ComPtr<IDWriteFontCollection> fonts;
    std::map<std::pair<std::string,std::string>,int> indices;
    Bytes records;
    Fonts() {
        ComPtr<IDWriteFactory> factory;
        if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                                          reinterpret_cast<IUnknown**>(factory.GetAddressOf()))))
            factory->GetSystemFontCollection(&fonts,FALSE);
    }
    int add(const std::string& family, const std::string& style) {
        const auto [it,inserted]=indices.emplace(std::make_pair(family,style),int(indices.size()));
        if (inserted) {
            const auto f=resolve(fonts.Get(),QString::fromStdString(family),QString::fromStdString(style.empty()?"Regular":style));
            records+=" << /Name "+literal(f.name)+" /Script 0 /FontType "+Bytes::number(f.type)+" /Synthetic 0 >>";
        }
        return it->second;
    }
};
Bytes properties(const TextContent& t) {
    const int align=t.alignment==TextAlignment::Center?2:t.alignment==TextAlignment::Right?1:0;
    return "<< /Justification "+Bytes::number(align)+
        " /FirstLineIndent 0.0 /StartIndent 0.0 /EndIndent 0.0 /SpaceBefore 0.0 /SpaceAfter 0.0"
        " /AutoHyphenate false /WordSpacing [ 0.8 1.0 1.33 ] /LetterSpacing [ 0.0 0.0 0.0 ]"
        " /GlyphSpacing [ 1.0 1.0 1.0 ] /AutoLeading 1.2 /LeadingType 0 /Hanging false"
        " /Burasagari false /KinsokuOrder 0 /EveryLineComposer false >>";
}
Bytes styleData(const TextContent& t, const TextRun* font, const TextRun* ink, Fonts& fonts) {
    const auto id=fonts.add(font?font->fontFamily:t.fontFamily,font?font->fontStyle:t.fontStyle);
    const double size=font?font->fontSize:t.fontSize;
    return "<< /Font "+Bytes::number(id)+" /FontSize "+decimal(size)+
        " /FauxBold false /FauxItalic false /AutoLeading "+(t.leading>0?"false":"true")+
        " /Leading "+decimal(t.leading)+" /HorizontalScale 1.0 /VerticalScale 1.0"
        " /Tracking "+Bytes::number(int(std::lround(t.tracking*1000/size)))+
        " /AutoKerning true /Kerning 0 /BaselineShift 0.0 /FontCaps 0 /FontBaseline 0 /Underline false"
        " /Strikethrough false /Ligatures true /DLigatures false /BaselineDirection 1 /Tsume 0.0"
        " /StyleRunAlignment 2 /Language 0 /NoBreak false /FillColor << /Type 1 /Values [ "+
        decimal(t.alpha)+" "+decimal(ink?ink->red:t.red)+" "+decimal(ink?ink->green:t.green)+" "+
        decimal(ink?ink->blue:t.blue)+" ] >> /StrokeColor << /Type 1 /Values [ 1.0 0.0 0.0 0.0 ] >>"
        " /FillFlag true /StrokeFlag false /FillFirst true /YUnderline 1 /OutlineWidth 1.0 >>";
}
struct Layout {
    bool box;
    double width,height;
    double anchorX,anchorY;
};
Bytes renderedShape(const Layout& layout) {
    const Bytes shape=layout.box?"1":"0";
    const Bytes bounds=layout.box ? "/BoxBounds [ 0.0 0.0 "+decimal(layout.width)+" "+decimal(layout.height)+" ]" :
                                    Bytes("/PointBase [ 0.0 0.0 ]");
    return "/Rendered << /Version 1 /Shapes << /WritingDirection 0 /Children [ << /ShapeType "+shape+
        " /Procession 0 /Lines << /WritingDirection 0 /Children [ ] >> /Cookie << /Photoshop << /ShapeType "+
        shape+" "+bounds+" /Base << /ShapeType "+shape+" /TransformPoint0 [ 1.0 0.0 ]"
        " /TransformPoint1 [ 0.0 1.0 ] /TransformPoint2 [ 0.0 0.0 ] >> >> >> >> ] >> >>";
}
Bytes resources(const Bytes& baseStyle, const Bytes& paragraph, const Fonts& fonts) {
    const auto normal=literal("Normal RGB");
    Bytes data="<< /KinsokuSet [ ";
    for (const QString& name : {QString("PhotoshopKinsokuHard"),QString("PhotoshopKinsokuSoft")}) {
        data+="<< /Name "+literal(name)+" /NoStart "+literal("、。，．？！：；”’）〕】》〉」』.,?!:;)]}")+
            " /NoEnd "+literal("“‘（〔【《〈「『([{")+" /Keep "+literal("……——")+" /Hanging "+literal("、。.,")+" >> ";
    }
    data+="] /MojiKumiSet [ ";
    for (int i=1;i<=4;++i)
        data+="<< /InternalName "+literal("Photoshop6MojiKumiSet"+QString::number(i))+" >> ";
    data+="] /TheNormalStyleSheet 0 /TheNormalParagraphSheet 0 /ParagraphSheetSet [ << /Name "+
        normal+" /DefaultStyleSheet 0 /Properties "+paragraph+" >> ] /StyleSheetSet [ << /Name "+
        normal+" /StyleSheetData "+baseStyle+" >> ] /FontSet ["+fonts.records+
        " << /Name "+literal("AdobeInvisFont")+" /Script 0 /FontType 0 /Synthetic 0 >> ]"
        " /SuperscriptSize 0.583 /SuperscriptPosition 0.333 /SubscriptSize 0.583"
        " /SubscriptPosition 0.333 /SmallCapSize 0.7 >>";
    return data;
}
// In a PSD the font and color spans share one run array. Reconcile their
// boundaries in UTF-16 offsets before collapsing CRLF pairs and appending the
// extra paragraph terminator required by EngineData (but not by Txt ).
struct Story {
    QString value;
    Bytes styles, styleLengths, paragraphs, paragraphLengths;
};
Story makeStory(const TextContent& t, const QString& source, Fonts& fonts) {
    Story story;
    std::vector<int> offsets(size_t(source.size())+1);
    for (int i=0;i<source.size();++i) {
        if (!(source[i]=='\n' && i>0 && source[i-1]=='\r'))
            story.value+=source[i]=='\n'?QChar('\r'):source[i];
        offsets[size_t(i)+1]=int(story.value.size());
    }
    const auto paragraph=properties(t);
    const Bytes adjusting=" /Adjustments << /Axis [ 1.0 0.0 1.0 ] /XY [ 0.0 0.0 ] >>";
    const Bytes block=" << /ParagraphSheet << /DefaultStyleSheet 0 /Properties "+paragraph+" >>"+adjusting+" >>";
    int start=0;
    for (int i=0;i<=story.value.size();++i) {
        if (i!=story.value.size() && story.value[i]!='\r') continue;
        story.paragraphs+=block;
        story.paragraphLengths+=" "+Bytes::number(i+1-start);
        start=i+1;
        // The matching PSD reader caps a single type record at 8 MB.
        if (story.paragraphs.size()>8000000) return {};
    }
    auto font=t.fontRuns.begin(), ink=t.colorRuns.begin();
    for (int pos=0;pos<source.size();) {
        int next=int(source.size());
        auto run=[&](auto& it, auto end) -> const TextRun* {
            while (it!=end && pos>=it->location+it->length) ++it;
            if (it==end) return nullptr;
            if (pos<it->location) { next=std::min(next,it->location); return nullptr; }
            next=std::min(next,it->location+it->length);
            return &*it;
        };
        const auto* face=run(font,t.fontRuns.end());
        const auto* color=run(ink,t.colorRuns.end());
        int count=offsets[size_t(next)]-offsets[size_t(pos)];
        if (next==source.size()) ++count;
        if (count) {
            story.styles+=" << /StyleSheet << /StyleSheetData "+styleData(t,face,color,fonts)+" >> >>";
            story.styleLengths+=" "+Bytes::number(count);
        }
        pos=next;
    }
    return story;
}
Bytes engineData(const Story& s,const Bytes& defaults,const Layout& layout) {
    return "\n\n<< /EngineDict << /Editor << /Text "+literal(s.value+'\r')+" >>\n"
        "/ParagraphRun << /DefaultRunData << /ParagraphSheet << /DefaultStyleSheet 0 /Properties << >> >>"
        " /Adjustments << /Axis [ 1.0 0.0 1.0 ] /XY [ 0.0 0.0 ] >> >> /RunArray ["+
        s.paragraphs+" ] /RunLengthArray ["+s.paragraphLengths+" ] /IsJoinable 1 >>\n"
        "/StyleRun << /DefaultRunData << /StyleSheet << /StyleSheetData << >> >> >> /RunArray ["+
        s.styles+" ] /RunLengthArray ["+s.styleLengths+" ] /IsJoinable 2 >>\n"
        "/GridInfo << /GridIsOn false /ShowGrid false /GridSize 18.0 /GridLeading 22.0"
        " /GridColor << /Type 1 /Values [ 0.0 0.0 0.0 1.0 ] >>"
        " /GridLeadingFillColor << /Type 1 /Values [ 0.0 0.0 0.0 1.0 ] >> /AlignLineHeightToGridFlags false >>"
        " /AntiAlias 3 /UseFractionalGlyphWidths true\n"+renderedShape(layout)+" >>\n"
        "/ResourceDict "+defaults+"\n/DocumentResources "+defaults+" >>";
}

// TextRaster places the DirectWrite layout 12 pixels inside its image, with
// the first baseline at 80% of the line height. Photoshop point text starts
// on that baseline, while paragraph text starts at the corner of its box.
constexpr double pad=12;
Layout layoutOf(const TextContent& t, double width, double height) {
    if (text::hasTextBox(t))
        return {true,std::max(1.,*t.boxWidth-2*pad),std::max(1.,*t.boxHeight-2*pad),pad,pad};
    const auto natural=std::max(1.,width-2*pad-0.1*t.fontSize);
    const double fraction=t.alignment==TextAlignment::Right?1.:t.alignment==TextAlignment::Center?0.5:0.;
    return {false,natural,std::max(1.,height-2*pad),pad+natural*fraction,pad+0.8*text::lineHeight(t)};
}
void boxDescriptors(TypeBlock& out,const Raster& raster,const Layout& box) {
    out.rect("bounds","Rctn",0,0,box.width,box.height);
    // Compute glyph bounds only for paragraph text. Fully transparent tiles
    // are often shared by the large, mostly blank area below the last line.
    int l=raster.width,t=raster.height,r=0,b=0;
    const int side=Raster::tileSide, across=(raster.width+side-1)/side;
    const Raster::Tile* empty=nullptr;
    for (size_t i=0;i<raster.tiles.size();++i) {
        const auto* tile=raster.tiles[i].get();
        if (!tile || tile==empty) continue;
        const int x=int(i)%across*side,y=int(i)/across*side;
        const int w=std::min(side,raster.width-x),h=std::min(side,raster.height-y);
        if (x>=l && x+w<=r && y>=t && y+h<=b) continue;
        bool used=false;
        for (int row=0;row<h;++row) {
            const auto* p=tile->pixels.data()+row*side;
            int a=0,z=w;
            while (a<w && !p[a].a) ++a;
            if (a==w) continue;
            used=true;
            while (z>a && !p[z-1].a) --z;
            l=std::min(l,x+a); t=std::min(t,y+row);
            r=std::max(r,x+z); b=std::max(b,y+row+1);
        }
        if (!used && w==side && h==side) empty=tile;
    }
    if (r>l && b>t) out.rect("boundingBox","boundingBox",l-pad,t-pad,r-pad,b-pad);
    else out.rect("boundingBox","boundingBox",0,0,0,0);
}
}

QByteArray photoshopTypeData(const Layer& layer,double dpi,int left,int top,int right,int bottom,int textIndex) {
    if (!layer.text || !layer.raster || !layer.transform.valid() || !text::textRunsValid(*layer.text) ||
        layer.raster->width<=0 || layer.raster->height<=0 || !std::isfinite(dpi) || dpi<=0 ||
        right<=left || bottom<=top || textIndex<0) return {};
    const auto& t=*layer.text;
    const auto source=QString::fromStdString(t.value);
    if (source.isEmpty() || source.contains(QChar::Null)) return {};
    const auto& tr=layer.transform;
    const double w=layer.raster->width,h=layer.raster->height;
    const auto layout=layoutOf(t,w,h);
    Fonts fonts;
    const auto story=makeStory(t,source,fonts);
    if (story.value.isEmpty()) return {};
    const auto base=styleData(t,nullptr,nullptr,fonts);
    const auto data=engineData(story,resources(base,properties(t),fonts),layout);
    // EngineData uses document pixels. Photoshop uses the document's DPI
    // resource to display typographic points, so no second scaling is needed.
    const double angle=std::remainder(tr.rotation,360.)*std::numbers::pi/180.;
    const double c=std::cos(angle),s=std::sin(angle);
    const double sx=(tr.flipX?-1.:1.)*tr.width/w,sy=(tr.flipY?-1.:1.)*tr.height/h;
    const auto anchor=tr.fromUnit({layout.anchorX/w,layout.anchorY/h});
    TypeBlock out;
    out.word(1); out.real(c*sx); out.real(s*sx); out.real(-s*sy); out.real(c*sy);
    out.real(anchor.x); out.real(anchor.y);
    out.word(50); out.integer(16); out.descriptor("TxLr",layout.box?8:6);
    out.key("Txt ","TEXT"); out.unicode(story.value);
    out.enumeration("textGridding","textGridding","None");
    out.enumeration("Ornt","Ornt","Hrzn");
    out.enumeration("AntA","Annt","AnSm");
    if (layout.box) boxDescriptors(out,*layer.raster,layout);
    out.key("TextIndex","long"); out.integer(quint32(textIndex));
    out.key("EngineData","tdta"); out.integer(quint32(data.size())); out.bytes.append(data);

    out.word(1); out.integer(16); out.descriptor("warp",5);
    out.enumeration("warpStyle","warpStyle","warpNone");
    for (const char* name : {"warpValue","warpPerspective","warpPerspectiveOther"}) {
        out.key(name,"doub"); out.real(0);
    }
    out.enumeration("warpRotate","Ornt","Hrzn");
    // Legacy placement rectangle is empty; transforms and EngineData own layout.
    for (int i=0;i<4;++i) out.integer(0);
    // Per-layer readers consume the declared length exactly, including these bytes.
    while (out.bytes.size()%4) out.bytes.append(char(0));
    if (out.bytes.size()>8000000) return {};
    return out.bytes;
}
} // namespace compositor::imaging

