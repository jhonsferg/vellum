// SPDX-License-Identifier: MIT
#include "render/export/html.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPicture.h"
#include "include/core/SkStream.h"
#include "include/svg/SkSVGCanvas.h"
#include "md4c-html.h"
#include "md4c.h"
#include "render/diagram/diagram.h"
#include "render/emoji.h"
#include "render/math/math.h"
#include "render/paragraph_builder.h"
#include "render/theme.h"

namespace vellum::render {

namespace {

constexpr uintmax_t kMaxImageBytes = 10U * 1024U * 1024U;
constexpr float kColumn = 760.0F;

std::string escape(std::string_view text) {
    std::string out;
    for (const char c : text) {
        switch (c) {
            case '&':
                out += "&amp;";
                break;
            case '<':
                out += "&lt;";
                break;
            case '>':
                out += "&gt;";
                break;
            case '"':
                out += "&quot;";
                break;
            default:
                out += c;
        }
    }
    return out;
}

std::string unescape(std::string_view text) {
    static constexpr std::pair<std::string_view, char> kEntities[] = {
        {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&amp;", '&'}};
    std::string out;
    for (size_t i = 0; i < text.size();) {
        const auto* found = std::ranges::find_if(
            kEntities, [&](const auto& e) { return text.substr(i).starts_with(e.first); });
        if (found != std::end(kEntities)) {
            out += found->second;
            i += found->first.size();
        } else {
            out += text[i++];
        }
    }
    return out;
}

// The Skia drawing as SVG, with text converted to paths so as not to depend on
// the reader's fonts.
std::string svg_of(const sk_sp<SkPicture>& picture, float width, float height) {
    SkDynamicMemoryWStream stream;
    {
        const auto canvas = SkSVGCanvas::Make(SkRect::MakeWH(width, height), &stream,
                                              SkSVGCanvas::kConvertTextToPaths_Flag);
        canvas->drawPicture(picture);
    }
    std::string svg(stream.bytesWritten(), '\0');
    stream.copyTo(svg.data());
    const size_t start = svg.find("<svg");
    if (start == std::string::npos) {
        return {};
    }
    svg.erase(0, start);
    // Adapts to the column without distortion.
    std::ostringstream box;
    box << " viewBox=\"0 0 " << width << ' ' << height << "\" style=\"max-width:100%;height:auto\"";
    svg.insert(4, box.str());
    return svg;
}

// Replaces each "open...close" span with what `make` returns (or keeps it).
template <typename Make>
void replace_spans(std::string& html, std::string_view open, std::string_view close, Make make) {
    for (size_t at = html.find(open); at != std::string::npos;) {
        const size_t end = html.find(close, at + open.size());
        if (end == std::string::npos) {
            return;
        }
        const std::string inner = html.substr(at + open.size(), end - at - open.size());
        const std::string result = make(inner);
        html.replace(at, end + close.size() - at, result);
        at = html.find(open, at + result.size());
    }
}

void render_diagrams(std::string& html, const Theme& theme) {
    for (const std::string_view language : {"mermaid", "plantuml", "puml"}) {
        const std::string open = "<pre><code class=\"language-" + std::string(language) + "\">";
        replace_spans(html, open, "</code></pre>", [&](const std::string& code) {
            const auto drawn = diagram::build(language, unescape(code), theme);
            return drawn ? "<figure>" + svg_of(drawn->picture, drawn->width, drawn->height) +
                               "</figure>"
                         : open + code + "</code></pre>";
        });
    }
}

void render_math(std::string& html, const Theme& theme) {
    const auto formula = [&](const std::string& code, bool display, const std::string& fallback) {
        const auto made =
            math::build(unescape(code), theme.base_font_size * (display ? 1.15F : 1.05F),
                        theme.text_color, display, kColumn);
        if (!made) {
            return fallback;
        }
        std::string svg = svg_of(made->picture, made->width, made->height);
        if (display) {
            return "<span class=\"math display\">" + svg + "</span>";
        }
        // The formula baseline on top of the text baseline.
        std::ostringstream shift;
        shift << "<span class=\"math\" style=\"vertical-align:" << (made->baseline - made->height)
              << "px\">";
        return shift.str() + svg + "</span>";
    };
    replace_spans(
        html, "<x-equation type=\"display\">", "</x-equation>",
        [&](const std::string& c) { return formula(c, true, "<code>$$" + c + "$$</code>"); });
    replace_spans(html, "<x-equation>", "</x-equation>", [&](const std::string& c) {
        return formula(c, false, "<code>$" + c + "$</code>");
    });
    replace_spans(html, "<pre><code class=\"language-math\">", "</code></pre>",
                  [&](const std::string& c) {
                      return formula(c, true, "<pre><code>" + c + "</code></pre>");
                  });
}

// Only what really is an image: a third-party document must not be able to slip
// another file of the disk into the page.
std::string image_type(const std::string& data) {
    if (data.starts_with("\x89PNG")) {
        return "image/png";
    }
    if (data.starts_with("\xFF\xD8\xFF")) {
        return "image/jpeg";
    }
    if (data.starts_with("GIF8")) {
        return "image/gif";
    }
    if (data.size() > 12 && data.starts_with("RIFF") && data.compare(8, 4, "WEBP") == 0) {
        return "image/webp";
    }
    const std::string_view head = std::string_view(data).substr(0, 1024);
    if ((head.starts_with("<svg") || head.starts_with("<?xml") || head.starts_with("<!--")) &&
        data.find("<svg") != std::string::npos) {
        return "image/svg+xml";
    }
    return {};
}

std::string base64(const std::string& data) {
    static constexpr char kDigits[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        const size_t left = data.size() - i;
        unsigned value = static_cast<unsigned>(static_cast<unsigned char>(data[i])) << 16U;
        if (left > 1) {
            value |= static_cast<unsigned>(static_cast<unsigned char>(data[i + 1])) << 8U;
        }
        if (left > 2) {
            value |= static_cast<unsigned char>(data[i + 2]);
        }
        out += kDigits[(value >> 18U) & 63U];
        out += kDigits[(value >> 12U) & 63U];
        out += left > 1 ? kDigits[(value >> 6U) & 63U] : '=';
        out += left > 2 ? kDigits[value & 63U] : '=';
    }
    return out;
}

std::string percent_decode(std::string_view text) {
    const auto digit = [](char c) {
        return c >= '0' && c <= '9'   ? c - '0'
               : c >= 'a' && c <= 'f' ? c - 'a' + 10
               : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                      : -1;
    };
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size() && digit(text[i + 1]) >= 0 &&
            digit(text[i + 2]) >= 0) {
            out += static_cast<char>((digit(text[i + 1]) * 16) + digit(text[i + 2]));
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

std::string embedded(const std::string& source, const std::string& base_dir) {
    namespace fs = std::filesystem;
    fs::path path(percent_decode(source));
    if (path.is_relative()) {
        path = fs::path(base_dir) / path;
    }
    std::error_code error;
    if (!fs::is_regular_file(path, error) || fs::file_size(path, error) > kMaxImageBytes) {
        return {};
    }
    std::ifstream in(path, std::ios::binary);
    std::ostringstream bytes;
    bytes << in.rdbuf();
    const std::string data = bytes.str();
    const std::string type = image_type(data);
    return type.empty() ? std::string() : "data:" + type + ";base64," + base64(data);
}

void embed_images(std::string& html, const std::string& base_dir, bool remote_images) {
    for (size_t at = html.find("<img "); at != std::string::npos; at = html.find("<img ", at + 4)) {
        const size_t end = html.find('>', at);
        const size_t src = html.find("src=\"", at);
        if (end == std::string::npos || src == std::string::npos || src > end) {
            continue;
        }
        const size_t from = src + 5;
        const size_t to = html.find('"', from);
        if (to == std::string::npos || to > end) {
            continue;
        }
        const std::string source = unescape(std::string_view(html).substr(from, to - from));
        if (source.starts_with("data:")) {
            continue;
        }
        if (source.find("://") != std::string::npos) {
            if (!remote_images) {
                html.replace(from, to - from, "");
            }
            continue;
        }
        if (const std::string data = embedded(source, base_dir); !data.empty()) {
            html.replace(from, to - from, data);
        }
    }
}

// Anchors like those of the viewer, so that "#section" links work.
void number_headings(std::string& html) {
    std::map<std::string, int> seen;
    for (size_t at = html.find("<h"); at != std::string::npos; at = html.find("<h", at + 2)) {
        if (at + 3 >= html.size() || html[at + 2] < '1' || html[at + 2] > '6' ||
            html[at + 3] != '>') {
            continue;
        }
        const size_t end = html.find(std::string("</h") + html[at + 2], at);
        if (end == std::string::npos) {
            break;
        }
        std::string text;
        bool tag = false;
        for (size_t i = at + 4; i < end; ++i) {
            tag = tag || html[i] == '<';
            if (!tag) {
                text += html[i];
            }
            tag = tag && html[i] != '>';
        }
        std::string slug = heading_slug(unescape(text));
        const int repeats = seen[slug]++;
        if (repeats > 0) {
            slug += "-" + std::to_string(repeats);
        }
        html.insert(at + 3, " id=\"" + escape(slug) + "\"");
    }
}

void mark_alerts(std::string& html) {
    static constexpr std::pair<std::string_view, std::string_view> kAlerts[] = {
        {"NOTE", "Nota"},
        {"TIP", "Consejo"},
        {"IMPORTANT", "Importante"},
        {"WARNING", "Atención"},
        {"CAUTION", "Precaución"}};
    for (const auto& [mark, title] : kAlerts) {
        const std::string open = "<blockquote>\n<p>[!" + std::string(mark) + "]";
        for (size_t at = html.find(open); at != std::string::npos; at = html.find(open, at)) {
            std::string lower(mark);
            std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            html.replace(at, open.size(),
                         "<blockquote class=\"alert " + lower + "\">\n<p class=\"title\">" +
                             std::string(tr(std::string(title))) + "</p>\n<p>");
        }
    }
}

// ":name:" emoji outside tags and code.
std::string add_emoji(const std::string& html) {
    std::string out;
    int code = 0;
    for (size_t at = 0; at < html.size();) {
        if (html[at] == '<') {
            const size_t end = std::min(html.find('>', at), html.size() - 1);
            const std::string_view tag = std::string_view(html).substr(at, end - at + 1);
            if (tag.starts_with("<code") || tag.starts_with("<pre") || tag.starts_with("<svg")) {
                ++code;
            } else if (tag.starts_with("</code") || tag.starts_with("</pre") ||
                       tag.starts_with("</svg")) {
                --code;
            }
            out += tag;
            at = end + 1;
        } else {
            const size_t end = std::min(html.find('<', at), html.size());
            const std::string_view text = std::string_view(html).substr(at, end - at);
            out += code > 0 ? std::string(text) : with_emoji(text);
            at = end;
        }
    }
    return out;
}

// The document cannot redirect the page on opening.
void defuse_meta(std::string& html) {
    for (size_t at = 0; at + 5 <= html.size(); ++at) {
        if (html[at] == '<' && std::tolower(static_cast<unsigned char>(html[at + 1])) == 'm' &&
            std::tolower(static_cast<unsigned char>(html[at + 2])) == 'e' &&
            std::tolower(static_cast<unsigned char>(html[at + 3])) == 't' &&
            std::tolower(static_cast<unsigned char>(html[at + 4])) == 'a') {
            html.replace(at, 1, "&lt;");
        }
    }
}

constexpr std::string_view kStyle = R"css(
body{font:16px/1.5 system-ui,sans-serif;color:#1f2328;background:#fff;margin:0}
main{max-width:760px;margin:0 auto;padding:32px 24px}
h1,h2{border-bottom:1px solid #d8dee4;padding-bottom:.3em}
a{color:#0969da}
pre{background:#f6f8fa;border:1px solid #d8dee4;border-radius:6px;padding:12px;overflow:auto}
code{font:0.9em ui-monospace,monospace;background:#f6f8fa;border-radius:4px;padding:.1em .3em}
pre code{padding:0;background:none}
blockquote{margin:1em 0;padding:0 1em;color:#59636e;border-left:3px solid #d0d7de}
.alert{color:inherit}.alert .title{font-weight:600}
.note{border-color:#0969da}.tip{border-color:#1a7f37}.important{border-color:#8250df}
.warning{border-color:#9a6700}.caution{border-color:#cf222e}
table{border-collapse:collapse}th,td{border:1px solid #d0d7de;padding:4px 12px}
tr:nth-child(even){background:#f6f8fa}th{background:#f6f8fa}
img,svg{max-width:100%}figure{margin:1em 0;text-align:center}
.math svg{display:inline-block;vertical-align:inherit}
.math.display{display:block;text-align:center;margin:1em 0}
.task-list-item{list-style:none}
@media print{main{max-width:none;padding:0}figure,pre,table,img{break-inside:avoid}}
)css";

}  // namespace

std::optional<std::string> export_html(std::string_view source, const std::string& base_dir,
                                       const std::string& title, bool remote_images) {
    std::string body;
    const int result = md_html(
        source.data(), static_cast<MD_SIZE>(source.size()),
        [](const MD_CHAR* text, MD_SIZE size, void* out) {
            static_cast<std::string*>(out)->append(text, size);
        },
        // Alerts and footnotes are vellum's own: see mark_alerts() and preprocess().
        &body,
        (MD_DIALECT_GITHUB & ~(MD_FLAG_ADMONITIONS | MD_FLAG_FOOTNOTES)) | MD_FLAG_LATEXMATHSPANS,
        0);
    if (result != 0) {
        return std::nullopt;
    }
    const Theme theme = light_theme();
    defuse_meta(body);
    number_headings(body);
    mark_alerts(body);
    embed_images(body, base_dir, remote_images);
    body = add_emoji(body);
    render_math(body, theme);
    render_diagrams(body, theme);

    // No scripts, forms or anything loaded from outside except images.
    const std::string images = remote_images ? "data: https: http:" : "data:";
    std::string page = "<!DOCTYPE html>\n<html lang=\"es\">\n<head>\n<meta charset=\"utf-8\">\n";
    page += "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; img-src " +
            images + "; style-src 'unsafe-inline'; form-action 'none'; base-uri 'none'\">\n";
    page += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n";
    page += "<meta name=\"generator\" content=\"vellum\">\n<title>" + escape(title) +
            "</title>\n<style>" + std::string(kStyle) + "</style>\n</head>\n<body>\n<main>\n";
    page += body + "</main>\n</body>\n</html>\n";
    return page;
}

}  // namespace vellum::render
