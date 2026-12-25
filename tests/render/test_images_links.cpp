// SPDX-License-Identifier: MIT
//
// Images (PNG/SVG/remote), HTML, links and editor. No window or GPU.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN  // no "small" macro and friends
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <atomic>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <thread>

#include "app/document_tab.h"
#include "app/links.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkSurface.h"
#include "render/document_renderer.h"
#include "render/html.h"
#include "render/image_store.h"
#include "render/scrolling.h"
#include "render/uri.h"

namespace fs = std::filesystem;
using vellum::app::DocumentTab;
using vellum::app::LinkTarget;
using vellum::app::resolve_link;
using vellum::render::DocumentRenderer;
using vellum::render::ImageState;
using vellum::render::ImageStore;
using vellum::render::ParagraphBlock;
using vellum::render::Theme;

namespace {

const std::string kFixtures = VELLUM_FIXTURES_DIR;

struct Layout {
    explicit Layout(const std::string& source, float width = 800.0F) {
        tab.load(source, kFixtures + "/doc.md");
        tab.paragraph_builder.build(*tab.document, theme, width, kFixtures);
    }
    [[nodiscard]] const std::vector<ParagraphBlock>& blocks() const {
        return tab.paragraph_builder.blocks();
    }
    Theme theme;
    DocumentTab tab;
};

std::vector<ParagraphBlock::InlineImage> all_images(const Layout& layout) {
    std::vector<ParagraphBlock::InlineImage> out;
    for (const auto& block : layout.blocks()) {
        out.insert(out.end(), block.images.begin(), block.images.end());
        for (const auto& row : block.table_rows) {
            for (const auto& cell : row.cells) {
                out.insert(out.end(), cell.images.begin(), cell.images.end());
            }
        }
    }
    return out;
}

SkColor pixel(const sk_sp<SkImage>& image, int x, int y) {
    SkBitmap bitmap;
    bitmap.allocPixels(SkImageInfo::MakeN32Premul(image->width(), image->height()));
    REQUIRE(image->readPixels(nullptr, bitmap.pixmap(), 0, 0));
    return bitmap.getColor(x, y);
}

// The few differences between Winsock and POSIX sockets.
#ifdef _WIN32
using Socket = SOCKET;
constexpr int kSendFlags = 0;
void start_sockets() {
    static const int result = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data);
    }();
    REQUIRE(result == 0);
}
void close_socket(Socket socket) { ::closesocket(socket); }
#else
using Socket = int;
constexpr int kSendFlags = MSG_NOSIGNAL;
void start_sockets() {}
void close_socket(Socket socket) { ::close(socket); }
#endif

// Minimal HTTP server on 127.0.0.1 to test downloads without a network.
class Server {
   public:
    Server() {
        start_sockets();
        socket_ = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        REQUIRE(::bind(socket_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
        REQUIRE(::listen(socket_, 8) == 0);
        socklen_t length = sizeof(address);
        ::getsockname(socket_, reinterpret_cast<sockaddr*>(&address), &length);
        port_ = ntohs(address.sin_port);
        thread_ = std::thread([this] { serve(); });
    }
    ~Server() {
#ifdef _WIN32
        close_socket(socket_);  // only closing wakes a blocked accept()
        thread_.join();
#else
        ::shutdown(socket_, SHUT_RDWR);
        thread_.join();
        close_socket(socket_);
#endif
    }
    [[nodiscard]] std::string url(const std::string& path) const {
        return "http://127.0.0.1:" + std::to_string(port_) + path;
    }
    std::atomic<int> requests{0};

   private:
    void serve() {
        while (true) {
            const Socket client = ::accept(socket_, nullptr, nullptr);
            if (client == static_cast<Socket>(-1)) {
                return;
            }
            char buffer[2048] = {};
            const auto read = ::recv(client, buffer, sizeof(buffer) - 1, 0);
            ++requests;
            const std::string request(buffer, read > 0 ? static_cast<size_t>(read) : 0);
            std::string status = "200 OK";
            std::string body;
            if (request.starts_with("GET /badge")) {
                std::ifstream file(kFixtures + "/img/badge_build.svg");
                body.assign(std::istreambuf_iterator<char>(file), {});
            } else if (request.starts_with("GET /huge")) {
                body.assign(9U * 1024U * 1024U, 'x');
            } else if (request.starts_with("GET /file-redirect")) {
                status = "302 Found\r\nLocation: file:///etc/passwd";
            } else {
                status = "404 Not Found";
            }
            const std::string head = "HTTP/1.1 " + status +
                                     "\r\nContent-Length: " + std::to_string(body.size()) +
                                     "\r\nConnection: close\r\n\r\n";
            ::send(client, head.data(), static_cast<int>(head.size()), kSendFlags);
            ::send(client, body.data(), static_cast<int>(body.size()), kSendFlags);
            close_socket(client);
        }
    }
    Socket socket_{};
    int port_ = 0;
    std::thread thread_;
};

}  // namespace

TEST_CASE("Un mapa de bits pegado se guarda como PNG", "[images]") {
    // 2x1 pixels, 24 bits: blue then red.
    const unsigned char bmp[] = {'B', 'M', 62, 0, 0, 0, 0,   0, 0, 0, 54, 0,   0,  0, 40, 0,
                                 0,   0,   2,  0, 0, 0, 1,   0, 0, 0, 1,  0,   24, 0, 0,  0,
                                 0,   0,   8,  0, 0, 0, 0,   0, 0, 0, 0,  0,   0,  0, 0,  0,
                                 0,   0,   0,  0, 0, 0, 255, 0, 0, 0, 0,  255, 0,  0};
    const std::string png = vellum::render::to_png(bmp, sizeof(bmp));
    REQUIRE(png.starts_with("\x89PNG"));
    CHECK(vellum::render::to_png("nada", 4).empty());
}

TEST_CASE("PNG local: tamaño natural, ajuste al ancho y atributos", "[images]") {
    auto& store = ImageStore::instance();
    const auto natural = store.get("img/paisaje.png", kFixtures, 4000.0F);
    REQUIRE(natural.state == ImageState::Ready);
    const auto small = store.get("img/paisaje.png", kFixtures, natural.width / 2.0F);
    CHECK(small.width == Catch::Approx(natural.width / 2.0F));
    CHECK(small.height == Catch::Approx(natural.height / 2.0F));
    const auto sized = store.get("img/paisaje.png", kFixtures, 4000.0F, 100.0F);
    CHECK(sized.width == Catch::Approx(100.0F));
    CHECK(sized.height == Catch::Approx(100.0F * natural.height / natural.width));
}

TEST_CASE("SVG: tamaño intrínseco, viewBox y píxeles", "[images][svg]") {
    auto& store = ImageStore::instance();
    const auto badge = store.get("img/badge_build.svg", kFixtures, 800.0F);
    REQUIRE(badge.state == ImageState::Ready);
    CHECK(badge.width == 96.0F);
    CHECK(badge.height == 20.0F);
    // Right half green, left grey.
    const SkColor right = pixel(badge.image, 90, 10);
    CHECK(SkColorGetG(right) > SkColorGetR(right) + 60);
    const SkColor left = pixel(badge.image, 4, 10);
    CHECK(std::abs(int(SkColorGetR(left)) - int(SkColorGetG(left))) < 8);

    const auto logo = store.get("img/logo.svg", kFixtures, 800.0F);
    REQUIRE(logo.state == ImageState::Ready);
    CHECK(logo.width == 240.0F);
    CHECK(logo.height == 120.0F);
    // Rasterised at the requested size (vector, no pixelation).
    const auto big = store.get("img/logo.svg", kFixtures, 800.0F, 480.0F);
    CHECK(big.image->width() == 480);
}

TEST_CASE("Imágenes inválidas no rompen nada", "[images]") {
    auto& store = ImageStore::instance();
    CHECK(store.get("img/falta.png", kFixtures, 100.0F).state == ImageState::Failed);
    CHECK(store.get("data:image/png;base64,AAAA", kFixtures, 100.0F).state == ImageState::Failed);
    CHECK(store.get("/dev/zero", kFixtures, 100.0F).state == ImageState::Failed);
    CHECK(store.get("/", kFixtures, 100.0F).state == ImageState::Failed);
    const fs::path broken = fs::temp_directory_path() / "vellum_roto.svg";
    std::ofstream(broken) << "<svg <<<";
    CHECK_NOTHROW(store.get(broken.string(), "", 100.0F));
    std::ofstream(broken)
        << "<svg xmlns='http://www.w3.org/2000/svg' width='90000' height='90000'/>";
    fs::last_write_time(broken, fs::file_time_type::clock::now() + std::chrono::seconds(5));
    CHECK(store.get(broken.string(), "", 100.0F).state == ImageState::Failed);
    fs::remove(broken);
}

TEST_CASE("Los badges seguidos comparten línea y enlazan", "[images][links]") {
    const Layout layout("[![a](img/badge_build.svg)](otro.md) [![b](img/badge_license.svg)](#x)");
    REQUIRE(layout.blocks().size() == 1);
    const ParagraphBlock& block = layout.blocks().front();
    REQUIRE(block.images.size() == 2);
    CHECK(block.height < 40.0F);
    const auto places = block.paragraph->getRectsForPlaceholders();
    REQUIRE(places.size() == 2);
    const float left = layout.theme.margin_x;
    const float y = block.top + places[0].rect.centerY();
    CHECK(DocumentRenderer::link_at(layout.tab.paragraph_builder, layout.theme,
                                    left + places[0].rect.centerX(), y) == "otro.md");
    CHECK(DocumentRenderer::link_at(layout.tab.paragraph_builder, layout.theme,
                                    left + places[1].rect.centerX(), y) == "#x");
}

TEST_CASE("HTML de README: alineación, imagen, formato y enlaces", "[html]") {
    const Layout layout(
        "<div align=\"center\">\n<img src=\"img/logo.svg\" width=\"120\">\n<h2>Título</h2>\n"
        "<p><a href=\"otro.md\">ir</a> <kbd>K</kbd> <!-- oculto --><script>no()</script></p>\n"
        "</div>\n");
    REQUIRE(layout.blocks().size() == 3);
    CHECK(layout.blocks()[0].images.size() == 1);
    CHECK(layout.blocks()[0].images[0].width == 120.0F);
    CHECK(layout.blocks()[1].heading_level == 2);
    CHECK(layout.blocks()[1].text == "Título");
    CHECK(layout.tab.paragraph_builder.find_heading("título") == 1);
    CHECK(layout.blocks()[2].text == "ir K");
    REQUIRE(layout.blocks()[2].links.size() == 1);
    CHECK(layout.blocks()[2].links[0].url == "otro.md");
    // Centred: the image placeholder sits in the middle of the width.
    const auto places = layout.blocks()[0].paragraph->getRectsForPlaceholders();
    CHECK(places[0].rect.centerX() == Catch::Approx(400.0F).margin(2.0));
}

TEST_CASE("Tokenizador HTML tolera entrada rota", "[html]") {
    using vellum::render::html::tokenize;
    for (const char* input :
         {"<", "<a", "<a href=\"", "<!--", "<//>", "a < b > c", "<p =x>", "&amp;&foo;&#x41;"}) {
        CHECK_NOTHROW(tokenize(input));
    }
    CHECK(tokenize("a < b").front().value == "a < b");
    CHECK(tokenize("&amp;&#x41;").front().value == "&A");
}

TEST_CASE("Documentos aleatorios no rompen el layout", "[robustness]") {
    const char* pieces[] = {"# ",
                            "- ",
                            "1. ",
                            "> ",
                            "```",
                            "\n",
                            "\n\n",
                            "|",
                            "---",
                            "*",
                            "**",
                            "`",
                            "[",
                            "](",
                            ")",
                            "![",
                            "<p>",
                            "</p>",
                            "<div align=center>",
                            "<img src=img/logo.svg>",
                            "<a href=x>",
                            "</a>",
                            "<b>",
                            "&amp;",
                            "ñ",
                            "😀",
                            " ",
                            "texto",
                            "\t",
                            "<!--",
                            "-->"};
    std::mt19937 random(1234);
    std::uniform_int_distribution<size_t> pick(0, std::size(pieces) - 1);
    for (int round = 0; round < 300; ++round) {
        std::string source;
        for (int i = 0; i < 60; ++i) {
            source += pieces[pick(random)];
        }
        INFO(source);
        const Layout layout(source, round % 2 == 0 ? 800.0F : 30.0F);
        float previous = 0.0F;
        for (const auto& block : layout.blocks()) {
            REQUIRE(block.top >= previous);
            previous = block.top;
        }
    }
}

TEST_CASE("Resolución de enlaces", "[links]") {
    const auto kind = [](const std::string& url) { return resolve_link(url, kFixtures).kind; };
    CHECK(kind("#a") == LinkTarget::Kind::Anchor);
    CHECK(kind("https://a.b") == LinkTarget::Kind::Web);
    CHECK(kind("HTTPS://a.b") == LinkTarget::Kind::Web);
    CHECK(kind("mailto:a@b.c") == LinkTarget::Kind::Web);
    CHECK(resolve_link("//a.b/x", kFixtures).value == "https://a.b/x");
    CHECK(kind("otro.md") == LinkTarget::Kind::Document);
    CHECK(kind("con%20espacios.md") == LinkTarget::Kind::Document);
    CHECK(kind("carpeta/") == LinkTarget::Kind::Directory);
    CHECK(kind("img/paisaje.png") == LinkTarget::Kind::External);
    CHECK(resolve_link("otro.md#secci%C3%B3n-destino", kFixtures).anchor == "sección-destino");
    CHECK(kind("file://" + kFixtures + "/otro.md") == LinkTarget::Kind::Document);
    // Nothing executable and no arbitrary schemes.
    CHECK(kind("peligro.sh") == LinkTarget::Kind::None);
    CHECK(kind("javascript:alert(1)") == LinkTarget::Kind::None);
    CHECK(kind("vscode://file/etc") == LinkTarget::Kind::None);
    CHECK(kind("no_existe.md") == LinkTarget::Kind::None);
    CHECK(kind("") == LinkTarget::Kind::None);
#ifdef _WIN32
    CHECK(vellum::app::file_url("C:\\a b\\#.png") == "C:\\a b\\#.png");
    CHECK(kind("file:///" + kFixtures + "/otro.md") == LinkTarget::Kind::Document);
#else
    CHECK(vellum::app::file_url("/a b/#.png") == "file:///a%20b/%23.png");
#endif
}

#ifdef _WIN32
TEST_CASE("Un documento no lleva a Windows a otra máquina de la red", "[links]") {
    namespace uri = vellum::render::uri;
    for (const char* url : {"\\\\malo\\recurso\\x.png", "%5C%5Cmalo%5Crecurso%5Cx.png",
                            "file:////malo/recurso/x.png"}) {
        CAPTURE(url);
        CHECK(uri::local_path(url, "C:\\docs").empty());
        CHECK(uri::local_path(url, "").empty());
    }
    // A document that is itself on the network keeps its relative and sibling paths.
    CHECK_FALSE(uri::local_path("img/x.png", "\\\\equipo\\docs").empty());
    CHECK_FALSE(uri::local_path("\\\\equipo\\otra\\x.png", "\\\\equipo\\docs").empty());
    CHECK(uri::local_path("\\\\malo\\x\\x.png", "\\\\equipo\\docs").empty());
}
#endif

TEST_CASE("Imágenes remotas: desactivadas, descarga, límites", "[images][remote]") {
    ImageStore::instance().clear();
    Server server;
    auto& store = ImageStore::instance();
    store.set_remote_enabled(false);
    CHECK(store.get(server.url("/badge.svg"), "", 800.0F).state == ImageState::Disabled);
    CHECK(server.requests == 0);

    store.set_remote_enabled(true);
    std::atomic<int> notified{0};
    store.set_on_loaded([&] { ++notified; });
    for (const char* path : {"/badge.svg", "/missing", "/huge", "/file-redirect"}) {
        CHECK(store.get(server.url(path), "", 800.0F).state == ImageState::Loading);
    }
    store.wait_idle();
    const auto badge = store.get(server.url("/badge.svg"), "", 800.0F);
    REQUIRE(badge.state == ImageState::Ready);
    CHECK(badge.width == 96.0F);
    CHECK(store.get(server.url("/missing"), "", 800.0F).state == ImageState::Failed);
    CHECK(store.get(server.url("/huge"), "", 800.0F).state == ImageState::Failed);
    CHECK(store.get(server.url("/file-redirect"), "", 800.0F).state == ImageState::Failed);
    CHECK(notified == 4);
    CHECK(server.requests == 4);  // everything comes from the cache
    store.set_on_loaded({});
    store.set_remote_enabled(false);
    store.clear();
    CHECK(store.cached_bytes() == 0);
}

TEST_CASE("Editor por líneas: cursor y posición son inversos", "[editor]") {
    DocumentRenderer renderer;
    const Theme theme;
    const std::string text = "# título\n\nsegunda línea con 😀 emoji\n\nfin";
    for (size_t pos = 0; pos <= text.size(); ++pos) {
        if (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xC0) == 0x80) {
            continue;
        }
        const SkRect caret = renderer.edit_caret_rect(theme, 900.0F, text, pos);
        INFO("byte " << pos);
        CHECK(renderer.edit_position_at(theme, 900.0F, text, caret.left() + 0.5F,
                                        caret.centerY()) == pos);
    }
    const float height = renderer.edit_content_height(theme, 900.0F, text);
    CHECK(renderer.edit_content_height(theme, 900.0F, text + "\nmás") > height);
    CHECK(renderer.edit_content_height(theme, 900.0F, "") > 0.0F);
    CHECK(renderer.edit_position_at(theme, 900.0F, text, 0.0F, 10000.0F) >= text.size() - 3);
}

TEST_CASE("El editor incremental pinta igual que uno nuevo", "[editor][render]") {
    const Theme theme;
    const auto render = [&](DocumentRenderer& renderer, const std::string& text) {
        const sk_sp<SkSurface> surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(500, 200));
        surface->getCanvas()->clear(SK_ColorBLACK);
        renderer.draw_edit(surface->getCanvas(), theme, 450.0F, 200.0F, text, 3, 0, true, 0.0F);
        SkBitmap bitmap;
        bitmap.allocPixels(surface->imageInfo());
        REQUIRE(surface->readPixels(bitmap, 0, 0));
        return std::string(static_cast<const char*>(bitmap.getPixels()), bitmap.computeByteSize());
    };
    DocumentRenderer incremental;
    render(incremental, "uno\ndos\ntres\ndos");
    DocumentRenderer fresh;
    CHECK(render(incremental, "uno\nDOS\n\ndos\ncuatro") ==
          render(fresh, "uno\nDOS\n\ndos\ncuatro"));
}

TEST_CASE("Deshacer hasta lo guardado deja la pestaña limpia", "[editor]") {
    DocumentTab tab;
    tab.load("hola");
    tab.insert_text("x");
    CHECK(tab.dirty);
    tab.undo();
    CHECK_FALSE(tab.dirty);
    tab.redo();
    CHECK(tab.dirty);
    tab.delete_backward();
    CHECK_FALSE(tab.dirty);
}

namespace {

// Document with every block type whose geometry depends on the width.
const char* const kRich =
    "# Título largo que en una ventana estrecha ocupa más de una línea seguro\n\n"
    "Párrafo con **negrita**, *cursiva*, `código` y un [enlace](https://a.b) que además es "
    "bastante largo para tener que ajustarse varias veces según el ancho disponible.\n\n"
    "- uno con un texto también largo para que el ajuste cambie con la ventana\n"
    "  1. anidado\n\n> cita larga que se ajusta dentro de su sangría sin salirse nunca\n\n"
    "```cpp\nint main() { return 0; }  // un comentario bastante largo en la misma línea\n```\n\n"
    "| columna uno | columna dos con un encabezado largo |\n|---|---:|\n"
    "| valor bastante extenso que obliga a repartir | 2 |\n\n---\n\n<p "
    "align=\"center\">centro</p>\n";

void require_same_geometry(const std::vector<ParagraphBlock>& a,
                           const std::vector<ParagraphBlock>& b) {
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        INFO("bloque " << i);
        CHECK(a[i].top == Catch::Approx(b[i].top));
        CHECK(a[i].height == Catch::Approx(b[i].height));
        CHECK(a[i].width == Catch::Approx(b[i].width));
        CHECK(a[i].column_widths == b[i].column_widths);
        CHECK(a[i].text == b[i].text);
    }
}

}  // namespace

TEST_CASE("Recolocar da la misma geometría que construir de cero", "[layout]") {
    Layout layout(kRich, 900.0F);
    auto& builder = layout.tab.paragraph_builder;
    for (const float width : {320.0F, 1600.0F, 150.0F, 900.0F, 611.0F}) {
        INFO("ancho " << width);
        REQUIRE(builder.reflow(layout.theme, width));
        const Layout fresh(kRich, width);
        require_same_geometry(builder.blocks(), fresh.blocks());
        CHECK(builder.content_height() ==
              Catch::Approx(fresh.tab.paragraph_builder.content_height()));
    }
}

TEST_CASE("update() no rehace nada si nada cambió", "[layout]") {
    Layout layout(kRich, 900.0F);
    auto& builder = layout.tab.paragraph_builder;
    const auto* first = builder.blocks().front().paragraph.get();
    builder.update(*layout.tab.document, layout.theme, 900.0F, kFixtures);
    builder.update(*layout.tab.document, layout.theme, 500.0F, kFixtures);
    CHECK(builder.blocks().front().paragraph.get() == first);  // same paragraph, repositioned
    layout.tab.insert_text("x");
    CHECK(layout.tab.stale);
    layout.tab.reparse();
    CHECK_FALSE(layout.tab.stale);
    builder.update(*layout.tab.document, layout.theme, 500.0F, kFixtures);
    CHECK(builder.blocks().front().text.starts_with("x"));
}

TEST_CASE("Con imágenes ajustadas al ancho se reconstruye", "[layout][images]") {
    Layout small("![a](img/badge_build.svg)", 900.0F);
    CHECK(small.tab.paragraph_builder.reflow(small.theme, 500.0F));
    CHECK_FALSE(small.tab.paragraph_builder.reflow(small.theme, 120.0F));
    Layout clamped("<img src=\"img/logo.svg\" width=\"2000\">", 600.0F);
    CHECK_FALSE(clamped.tab.paragraph_builder.reflow(clamped.theme, 700.0F));
    clamped.tab.paragraph_builder.update(*clamped.tab.document, clamped.theme, 700.0F, kFixtures);
    CHECK(clamped.blocks().front().images.front().width == Catch::Approx(700.0F));
    Layout percent("<img src=\"img/logo.svg\" width=\"50%\">", 600.0F);
    CHECK_FALSE(percent.tab.paragraph_builder.reflow(percent.theme, 700.0F));
}

TEST_CASE("Desplazamiento: visibilidad, ancla y barra", "[scroll]") {
    using namespace vellum::render;
    std::string source;
    for (int i = 0; i < 40; ++i) {
        source += "Párrafo " + std::to_string(i) +
                  " con texto suficiente para ajustarse cuando la ventana es estrecha.\n\n";
    }
    Layout layout(source, 900.0F);
    const auto& blocks = layout.blocks();
    CHECK(first_block_below(blocks, -5.0F) == 0);
    CHECK(first_block_below(blocks, blocks[7].top + 1.0F) == 7);
    CHECK(first_block_below(blocks, 1e9F) == blocks.size());

    // The block that was on top stays on top after narrowing the window.
    const float offset = blocks[20].top + (blocks[20].height / 2.0F);
    const ScrollAnchor anchor = capture_anchor(blocks, offset);
    CHECK(anchor.block == 20);
    REQUIRE(layout.tab.paragraph_builder.reflow(layout.theme, 250.0F));
    const float moved = anchor_offset(layout.blocks(), anchor);
    CHECK(moved > offset);
    CHECK(first_block_below(layout.blocks(), moved) == 20);
    CHECK(anchor_offset(blocks, capture_anchor(blocks, 0.0F)) == 0.0F);

    CHECK_FALSE(scrollbar_thumb(600.0F, 500.0F, 0.0F).visible);
    const Thumb end = scrollbar_thumb(600.0F, 6000.0F, 5400.0F);
    CHECK(end.top + end.height == Catch::Approx(600.0F));
    CHECK(scrollbar_thumb(600.0F, 1e7F, 0.0F).height == kMinThumb);
    CHECK(offset_for_thumb(600.0F, 6000.0F, end.top) == Catch::Approx(5400.0F));
    CHECK(offset_for_thumb(600.0F, 6000.0F, -50.0F) == 0.0F);
}

TEST_CASE("La animación de scroll llega al destino sin pasarse", "[scroll]") {
    float position = 0.0F;
    int frames = 0;
    while (position != 1000.0F && frames < 200) {
        const float next = vellum::render::approach(position, 1000.0F, 1.0F / 144.0F);
        REQUIRE(next > position);
        REQUIRE(next <= 1000.0F);
        position = next;
        ++frames;
    }
    CHECK(position == 1000.0F);
    CHECK(frames / 144.0F < 0.45F);  // less than half a second
}

TEST_CASE("Clic e hit-test usan el bloque correcto en un documento largo", "[links][scroll]") {
    std::string source;
    for (int i = 0; i < 200; ++i) {
        source += "[enlace " + std::to_string(i) + "](u" + std::to_string(i) + ")\n\n";
    }
    const Layout layout(source);
    for (const size_t i : {0U, 1U, 99U, 199U}) {
        const auto& block = layout.blocks()[i];
        const float y = block.top + (block.height / 2.0F);
        CHECK(DocumentRenderer::link_at(layout.tab.paragraph_builder, layout.theme,
                                        layout.theme.margin_x + 10.0F,
                                        y) == "u" + std::to_string(i));
        CHECK(DocumentRenderer::hit_test(layout.tab.paragraph_builder, layout.theme, 30.0F, y)
                  .block == static_cast<int>(i));
    }
}

namespace {

std::string long_document(int sections) {
    std::string source;
    for (int i = 0; i < sections; ++i) {
        source += "## Sección " + std::to_string(i) + "\n\n" + kRich + "\n" +
                  "- [ ] tarea\n1. numerado\n\n![b](img/badge_build.svg)\n\n";
    }
    return source;
}

}  // namespace

TEST_CASE("Perezoso: construido entero coincide con el inmediato", "[layout][lazy]") {
    const std::string source = long_document(6);
    const Layout eager(source, 700.0F);
    Layout lazy("", 700.0F);
    lazy.tab.paragraph_builder.set_lazy(true);
    lazy.tab.load(source, kFixtures + "/doc.md");
    auto& builder = lazy.tab.paragraph_builder;
    builder.update(*lazy.tab.document, lazy.theme, 700.0F, kFixtures);
    REQUIRE(lazy.blocks().size() == eager.blocks().size());
    // Only rules, HTML, images and lone list markers are built up front.
    CHECK(builder.ready_blocks() < lazy.blocks().size() / 2);
    // The outline needs the headings before they are built.
    for (size_t i = 0; i < eager.blocks().size(); ++i) {
        CHECK(lazy.blocks()[i].heading_level == eager.blocks()[i].heading_level);
        if (eager.blocks()[i].heading_level > 0) {
            CHECK_FALSE(lazy.blocks()[i].ready());
            CHECK(lazy.blocks()[i].text == eager.blocks()[i].text);
        }
    }

    (void)builder.ensure(0.0F, 1e7F);  // everything on screen
    CHECK(builder.ready_blocks() == lazy.blocks().size());
    require_same_geometry(lazy.blocks(), eager.blocks());
    for (size_t i = 0; i < eager.blocks().size(); ++i) {
        CHECK(lazy.blocks()[i].marker == eager.blocks()[i].marker);
        CHECK(lazy.blocks()[i].type == eager.blocks()[i].type);
        CHECK(lazy.blocks()[i].quote_bars == eager.blocks()[i].quote_bars);
    }
}

TEST_CASE("Perezoso: recorrer el documento mantiene la posición y acota lo construido",
          "[layout][lazy]") {
    using namespace vellum::render;
    Layout lazy("", 700.0F);
    auto& builder = lazy.tab.paragraph_builder;
    builder.set_lazy(true);
    lazy.tab.load(long_document(150), kFixtures + "/doc.md");
    builder.update(*lazy.tab.document, lazy.theme, 700.0F, kFixtures);
    constexpr float kView = 600.0F;
    float offset = 0.0F;
    size_t most = 0;
    for (int step = 0; step < 600; ++step) {
        // Going down and then up.
        offset = std::clamp(offset + (step < 400 ? 450.0F : -450.0F), 0.0F,
                            std::max(0.0F, builder.content_height() - kView));
        const ScrollAnchor before = capture_anchor(lazy.blocks(), offset);
        offset = builder.ensure(offset, kView);
        const ScrollAnchor after = capture_anchor(lazy.blocks(), offset);
        REQUIRE(after.block == before.block);
        // Everything visible is built.
        for (size_t i = first_block_below(lazy.blocks(), offset);
             i < lazy.blocks().size() && lazy.blocks()[i].top < offset + kView; ++i) {
            REQUIRE(lazy.blocks()[i].ready());
        }
        most = std::max(most, builder.ready_blocks());
    }
    // Always built per section: 2 headings, rule, HTML and image; of the rest, only
    // what is near the screen.
    CHECK(most < 150 * 5 + 200);
    CHECK(most < lazy.blocks().size() / 2);
}

TEST_CASE("Perezoso: copiar texto no construido y recolocar", "[layout][lazy]") {
    const std::string source = long_document(40);
    const Layout eager(source, 700.0F);
    Layout lazy("", 700.0F);
    auto& builder = lazy.tab.paragraph_builder;
    builder.set_lazy(true);
    lazy.tab.load(source, kFixtures + "/doc.md");
    builder.update(*lazy.tab.document, lazy.theme, 700.0F, kFixtures);
    const float height = builder.content_height();
    const vellum::render::SelectionInfo all{true, 0, 0, static_cast<int>(lazy.blocks().size()) - 1,
                                            SIZE_MAX};
    builder.ensure_text(0, lazy.blocks().size() - 1);
    CHECK(builder.content_height() == height);  // nothing moves
    CHECK(DocumentRenderer::selected_text(builder, all) ==
          DocumentRenderer::selected_text(eager.tab.paragraph_builder, all));

    (void)builder.ensure(0.0F, 600.0F);
    builder.update(*lazy.tab.document, lazy.theme, 400.0F, kFixtures);
    (void)builder.ensure(0.0F, 1e7F);
    const Layout narrow(source, 400.0F);
    require_same_geometry(lazy.blocks(), narrow.blocks());
}

TEST_CASE("Las imágenes que cambian o aparecen en disco se recargan", "[images]") {
    auto& store = ImageStore::instance();
    store.clear();
    const fs::path file = fs::temp_directory_path() / "vellum_cambia.svg";
    fs::remove(file);
    CHECK(store.get(file.string(), "", 500.0F).state == ImageState::Failed);
    CHECK_FALSE(store.refresh_local());
    const auto write = [&](int width) {
        std::ofstream(file) << "<svg xmlns='http://www.w3.org/2000/svg' width='" << width
                            << "' height='10'/>";
    };
    write(20);
    CHECK(store.refresh_local());
    CHECK(store.get(file.string(), "", 500.0F).width == 20.0F);
    CHECK_FALSE(store.refresh_local());
    write(40);
    fs::last_write_time(file, fs::file_time_type::clock::now() + std::chrono::seconds(5));
    CHECK(store.refresh_local());
    CHECK(store.get(file.string(), "", 500.0F).width == 40.0F);
    fs::remove(file);
    CHECK(store.refresh_local());
}
