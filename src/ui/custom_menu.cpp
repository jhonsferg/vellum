// SPDX-License-Identifier: MIT
#include "ui/custom_menu.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"
#include "platform/paths.h"
#include "render/fonts.h"
#include "render/theme.h"
#include "ui/chrome.h"
#include "ui/style.h"

namespace vellum::ui {

namespace {

constexpr float kItemHeight = 30.0F;
constexpr float kSeparator = 9.0F;
constexpr float kPadY = 6.0F;
constexpr float kInset = 6.0F;     // from the edge to the highlight
constexpr float kTextPad = 14.0F;  // from the edge to the text
constexpr float kShortcutGap = 40.0F;
constexpr float kCheckGutter = 18.0F;  // only in lists with checkable options
constexpr float kMinWidth = 220.0F;
constexpr float kTitlePad = 10.0F;
constexpr float kTitlesLeft = 8.0F;

SkFont title_font() { return render::ui_font(13.0F); }
SkFont item_font() { return render::ui_font(13.0F); }
SkFont shortcut_font() { return render::ui_font(11.5F); }

float height_of(const CustomMenu::Item& item) { return item.separator ? kSeparator : kItemHeight; }

bool selectable(const CustomMenu::Item& item) {
    return !item.separator && item.enabled && (item.id >= 0 || !item.children.empty());
}

float height_of_all(const std::vector<CustomMenu::Item>& items) {
    float total = 2.0F * kPadY;
    for (const CustomMenu::Item& item : items) {
        total += height_of(item);
    }
    return total;
}

float gutter_of(const std::vector<CustomMenu::Item>& items) {
    return std::ranges::any_of(items, &CustomMenu::Item::checkable) ? kCheckGutter : 0.0F;
}

float width_of(const std::vector<CustomMenu::Item>& items) {
    float width = kMinWidth;
    for (const CustomMenu::Item& item : items) {
        float row = text_width(item_font(), item.label) + (2.0F * kTextPad) + gutter_of(items);
        if (!item.shortcut.empty()) {
            row += kShortcutGap + text_width(shortcut_font(), item.shortcut);
        }
        if (!item.children.empty()) {
            row += kShortcutGap;
        }
        width = std::max(width, row);
    }
    return width;
}

// Item of the list that covers height `y`, or -1.
int row_at(const std::vector<CustomMenu::Item>& items, const SkRect& box, float x, float y) {
    if (!box.contains(x, y)) {
        return -1;
    }
    float top = box.top() + kPadY;
    for (size_t i = 0; i < items.size(); ++i) {
        const float height = height_of(items[i]);
        if (y >= top && y < top + height) {
            return selectable(items[i]) ? static_cast<int>(i) : -1;
        }
        top += height;
    }
    return -1;
}

}  // namespace

namespace {

template <typename Items, typename Visit>
void visit_items(Items& items, const Visit& visit) {
    for (auto& item : items) {
        visit(item);
        visit_items(item.children, visit);
    }
}

}  // namespace

void CustomMenu::build_default_menu() {
    const Item line{"", "", -1, true, true};
    const auto check = [](const char* label, const char* shortcut, int id) {
        Item item{label, shortcut, id};
        item.checkable = true;
        return item;
    };
    Item recent{"Recientes", "", -1};
    recent.children = {{"(vacío)", "", -1, false}};
    Item theme{"Tema", "", -1};
    theme.children = {check("Del sistema", "", kThemeSystem), check("Claro", "", kThemeLight),
                      check("Oscuro", "", kThemeDark)};

    Item table{"Tabla", "", -1};
    constexpr const char* kTableItems[] = {
        "Ordenar columnas", "Celda siguiente",      "Celda anterior",   "Fila debajo",
        "Eliminar fila",    "Columna a la derecha", "Eliminar columna", "Alinear a la izquierda",
        "Centrar",          "Alinear a la derecha"};
    for (int i = 0; i < 10; ++i) {
        table.children.push_back({kTableItems[i],
                                  i == 1   ? "Tab"
                                  : i == 2 ? "Shift+Tab"
                                           : "",
                                  kTable + i});
    }

    Item spelling{"Corrector ortográfico", "", -1};
    spelling.children = {check("Desactivado", "", kSpellOff)};
    for (size_t i = 0; i < dictionaries_.size(); ++i) {
        Item item{dictionaries_[i], "", kSpellFirst + static_cast<int>(i)};
        item.checkable = true;
        spelling.children.push_back(std::move(item));
    }

    Item idiom{"Idioma", "", -1};
    idiom.children = {check("Español", "", kLangEs), check("English", "", kLangEn),
                      check("Del sistema", "", kLangSystem)};

    menus_ = {
        {"Archivo",
         {{"Nuevo", "Ctrl+N", 0},
          {"Abrir…", "Ctrl+O", 1},
          recent,
          line,
          {"Guardar", "Ctrl+S", 2},
          {"Guardar como…", "Ctrl+Shift+S", 3},
          check("Guardar automáticamente", "", kAutosave),
          line,
          {"Exportar a PDF…", "Ctrl+Shift+E", 5},
          {"Exportar a HTML…", "", 6},
          {"Imprimir…", "Ctrl+P", 7},
          line,
          {"Salir", "Ctrl+Q", 4}}},
        {"Edición",
         {{"Deshacer", "Ctrl+Z", 10},
          {"Rehacer", "Ctrl+Y", 11},
          line,
          {"Cortar", "Ctrl+X", 12},
          {"Copiar", "Ctrl+C", 13},
          {"Pegar", "Ctrl+V", 14},
          {"Seleccionar todo", "Ctrl+A", kSelectAll},
          {"Copiar como HTML", "", kCopyHtml},
          line,
          {"Buscar…", "Ctrl+F", 40},
          {"Reemplazar…", "Ctrl+H", 41},
          {"Buscar en la carpeta…", "Ctrl+Shift+F", kFolderSearch}}},
        {"Formato",
         {{"Negrita", "Ctrl+B", 60},
          {"Cursiva", "Ctrl+I", 61},
          {"Código en línea", "", 62},
          line,
          {"Encabezado", "", 64},
          line,
          {"Lista", "", 65},
          {"Lista numerada", "", 66},
          {"Casilla de tarea", "", 67},
          {"Cita", "", 68},
          line,
          table}},
        {"Insertar",
         {{"Enlace", "Ctrl+Shift+L", 63},
          {"Imagen…", "", kInsertImage},
          line,
          {"Tabla", "", kInsertTable},
          {"Bloque de código", "", kInsertCode},
          {"Fórmula", "", kInsertFormula},
          {"Diagrama", "", kInsertDiagram}}},
        {"Ver",
         {check("Editor", "Ctrl+E", kToggleView),
          check("Vista dividida", "F8", kSplit),
          line,
          check("Índice de encabezados", "Ctrl+Shift+O", kOutline),
          check("Archivos de la carpeta", "Ctrl+Shift+D", kFiles),
          check("Modo lectura", "F11", kReading),
          check("Concentración", "F7", kFocus),
          check("Máquina de escribir", "F9", kTypewriter),
          check("Edición en vivo", "F6", kLive),
          line,
          {"Acercar", "Ctrl++", 22},
          {"Alejar", "Ctrl+-", 23},
          {"Tamaño normal", "Ctrl+0", 24},
          line,
          theme,
          check("Letra con serifa", "", kSerif),
          idiom,
          check("Imágenes remotas", "", kRemoteImages)}},
        {"Ir",
         {{"Volver", "Alt+Izq", 26},
          {"Avanzar", "Alt+Der", 27},
          line,
          {"Encabezado anterior", "", kPreviousHeading},
          {"Encabezado siguiente", "", kNextHeading},
          {"Ir a encabezado…", "", kGoToHeading},
          line,
          {"Pestaña anterior", "Ctrl+Shift+Tab", kPreviousTab},
          {"Pestaña siguiente", "Ctrl+Tab", kNextTab},
          line,
          {"Paleta de comandos…", "Ctrl+K", 31}}},
        {"Herramientas", {spelling, line, {"Configuración…", "Ctrl+,", 29}}},
        {"Ayuda", {{"Atajos de teclado", "", kShortcuts}, {"Acerca de vellum", "", 30}}},
    };
    recent_submenu_index_ = 0;
    translate_menus();
}

void CustomMenu::translate_menus() {
    for (Submenu& menu : menus_) {
        menu.title = tr(menu.title);
        visit_items(menu.items, [](Item& item) {
            item.label = tr(item.label);
            item.shortcut = tr(item.shortcut);
        });
    }
}

void CustomMenu::set_dictionaries(std::vector<std::string> names) {
    dictionaries_ = std::move(names);
    build_default_menu();
}

void CustomMenu::retranslate() { build_default_menu(); }

void CustomMenu::set_checked(int id, bool checked) {
    for (Submenu& menu : menus_) {
        visit_items(menu.items, [&](Item& item) {
            if (item.id == id) {
                item.checked = checked;
            }
        });
    }
}

void CustomMenu::set_enabled(int id, bool enabled) {
    for (Submenu& menu : menus_) {
        visit_items(menu.items, [&](Item& item) {
            if (item.id == id) {
                item.enabled = enabled;
            }
        });
    }
}

void CustomMenu::set_callbacks(MenuCallbacks cb) { callbacks_ = std::move(cb); }

SkRect CustomMenu::title_rect(size_t menu) const {
    const SkFont font = title_font();
    float x = kTitlesLeft;
    for (size_t i = 0; i < menu; ++i) {
        x += text_width(font, menus_[i].title) + (2.0F * kTitlePad);
    }
    return SkRect::MakeXYWH(x, 4.0F, text_width(font, menus_[menu].title) + (2.0F * kTitlePad),
                            kMenubarHeight - 8.0F);
}

int CustomMenu::title_at(float x, float y) const {
    if (y < 0.0F || y >= kMenubarHeight) {
        return -1;
    }
    for (size_t i = 0; i < menus_.size(); ++i) {
        const SkRect box = title_rect(i);
        if (x >= box.left() && x < box.right()) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

SkRect CustomMenu::dropdown_rect() const {
    if (active_dropdown_ < 0) {
        return SkRect::MakeEmpty();
    }
    const auto& items = menus_[static_cast<size_t>(active_dropdown_)].items;
    return SkRect::MakeXYWH(title_rect(static_cast<size_t>(active_dropdown_)).left(),
                            kMenubarHeight + 2.0F, width_of(items), height_of_all(items));
}

const std::vector<CustomMenu::Item>& CustomMenu::submenu_items() const {
    return menus_[static_cast<size_t>(active_dropdown_)]
        .items[static_cast<size_t>(submenu_)]
        .children;
}

SkRect CustomMenu::submenu_rect() const {
    if (active_dropdown_ < 0 || submenu_ < 0) {
        return SkRect::MakeEmpty();
    }
    const SkRect parent = dropdown_rect();
    float top = parent.top();
    const auto& items = menus_[static_cast<size_t>(active_dropdown_)].items;
    for (int i = 0; i < submenu_; ++i) {
        top += height_of(items[static_cast<size_t>(i)]);
    }
    const auto& children = submenu_items();
    return SkRect::MakeXYWH(parent.right() - 2.0F, top, width_of(children),
                            height_of_all(children));
}

int CustomMenu::item_at(float x, float y) const {
    if (active_dropdown_ < 0) {
        return -1;
    }
    return row_at(menus_[static_cast<size_t>(active_dropdown_)].items, dropdown_rect(), x, y);
}

int CustomMenu::subitem_at(float x, float y) const {
    return submenu_ < 0 ? -1 : row_at(submenu_items(), submenu_rect(), x, y);
}

void CustomMenu::draw_menubar(SkCanvas* canvas, float width, const render::Theme& theme,
                              ViewMode /*mode*/) const {
    canvas->drawRect(SkRect::MakeWH(width, kMenubarHeight), fill(theme.menubar_bg_color));
    canvas->drawRect(SkRect::MakeXYWH(0.0F, kMenubarHeight - 1.0F, width, 1.0F),
                     fill(theme.chrome_border_color));
    const SkFont font = title_font();
    for (size_t i = 0; i < menus_.size(); ++i) {
        const SkRect box = title_rect(i);
        const bool open = std::cmp_equal(i, active_dropdown_);
        if (open) {
            highlight(canvas, box, theme.hover_color);
        }
        text(canvas, menus_[i].title, box.left() + kTitlePad,
             centered_baseline(font, box.centerY()), font,
             open ? theme.heading_color : theme.chrome_text_color);
    }
}

void CustomMenu::draw_dropdown(SkCanvas* canvas, float /*width*/,
                               const render::Theme& theme) const {
    if (active_dropdown_ < 0) {
        return;
    }
    const SkRect box = dropdown_rect();
    begin_fade(canvas, box, fade_);
    draw_items(canvas, theme, box, menus_[static_cast<size_t>(active_dropdown_)].items,
               hover_item_);
    if (submenu_ >= 0) {
        draw_items(canvas, theme, submenu_rect(), submenu_items(), sub_hover_);
    }
    canvas->restore();
}

void CustomMenu::draw_items(SkCanvas* canvas, const render::Theme& theme, const SkRect& box,
                            const std::vector<Item>& items, int hover) const {
    panel(canvas, box, theme);
    const SkFont font = item_font();
    const SkFont small = shortcut_font();
    float top = box.top() + kPadY;
    const float gutter = gutter_of(items);
    for (size_t i = 0; i < items.size(); ++i) {
        const Item& item = items[i];
        const float height = height_of(item);
        if (item.separator) {
            canvas->drawRect(SkRect::MakeXYWH(box.left() + kTextPad, top + (height / 2.0F),
                                              box.width() - (2.0F * kTextPad), 1.0F),
                             fill(theme.popup_border_color));
        } else {
            const bool hovered = std::cmp_equal(i, hover);
            if (hovered) {
                highlight(canvas,
                          SkRect::MakeXYWH(box.left() + kInset, top, box.width() - (2.0F * kInset),
                                           height),
                          theme.hover_color);
            }
            const float middle = top + (height / 2.0F);
            if (item.checked) {
                const float x = box.left() + kTextPad;
                SkPaint pen = stroke(theme.chrome_accent_color, 1.8F);
                pen.setAntiAlias(true);
                canvas->drawLine(x, middle, x + 3.5F, middle + 3.5F, pen);
                canvas->drawLine(x + 3.5F, middle + 3.5F, x + 10.0F, middle - 4.0F, pen);
            }
            text(canvas, item.label, box.left() + kTextPad + gutter,
                 centered_baseline(font, middle), font,
                 !item.enabled ? theme.muted_text_color
                 : hovered     ? theme.heading_color
                               : theme.text_color);
            if (!item.shortcut.empty()) {
                text(canvas, item.shortcut,
                     box.right() - kTextPad - text_width(small, item.shortcut),
                     centered_baseline(small, middle), small, theme.muted_text_color);
            }
            if (!item.children.empty()) {
                const float x = box.right() - kTextPad - 4.0F;
                const SkPaint pen = stroke(theme.muted_text_color, 1.4F);
                canvas->drawLine(x, middle - 4.0F, x + 4.0F, middle, pen);
                canvas->drawLine(x + 4.0F, middle, x, middle + 4.0F, pen);
            }
        }
        top += height;
    }
}

std::vector<CustomMenu::Command> CustomMenu::commands() const {
    std::vector<Command> found;
    // The palette itself is not offered inside the palette.
    const auto wanted = [](const Item& item) {
        return selectable(item) && item.id >= 0 && item.id != 31;
    };
    for (const Submenu& menu : menus_) {
        for (const Item& item : menu.items) {
            if (wanted(item)) {
                found.push_back({item.label, item.shortcut, item.id});
            }
            for (const Item& child : item.children) {
                // "Clear the list" (34) stays in its menu.
                if (wanted(child) && child.id != 34) {
                    const std::string parent = child.id >= 100 && child.id < kSpellFirst
                                                   ? std::string(tr("Abrir reciente"))
                                                   : item.label;
                    found.push_back({parent + ": " + child.label, child.shortcut, child.id});
                }
            }
        }
    }
    return found;
}

void CustomMenu::open(int menu) {
    if (menu == active_dropdown_) {
        return;
    }
    // Jumping from one menu to another does not replay the appearance.
    if (active_dropdown_ < 0) {
        fade_.start();
    }
    active_dropdown_ = menu;
    hover_item_ = -1;
    submenu_ = -1;
    sub_hover_ = -1;
}

void CustomMenu::activate(int id) {
    close_dropdown();
    switch (id) {
        case 0:
            if (callbacks_.on_new) callbacks_.on_new();
            break;
        case 1:
            if (callbacks_.on_open) callbacks_.on_open();
            break;
        case 2:
            if (callbacks_.on_save) callbacks_.on_save();
            break;
        case 3:
            if (callbacks_.on_save_as) callbacks_.on_save_as();
            break;
        case 4:
            if (callbacks_.on_quit) callbacks_.on_quit();
            break;
        case 5:
            if (callbacks_.on_export) callbacks_.on_export("pdf");
            break;
        case 6:
            if (callbacks_.on_export) callbacks_.on_export("html");
            break;
        case 7:
            if (callbacks_.on_print) callbacks_.on_print();
            break;
        case 10:
            if (callbacks_.on_undo) callbacks_.on_undo();
            break;
        case 11:
            if (callbacks_.on_redo) callbacks_.on_redo();
            break;
        case 12:
            if (callbacks_.on_cut) callbacks_.on_cut();
            break;
        case 13:
            if (callbacks_.on_copy) callbacks_.on_copy();
            break;
        case 14:
            if (callbacks_.on_paste) callbacks_.on_paste();
            break;
        case 20:
            if (callbacks_.on_toggle_view) callbacks_.on_toggle_view();
            break;
        case 21:
            if (callbacks_.on_toggle_remote_images) callbacks_.on_toggle_remote_images();
            break;
        case 22:
            if (callbacks_.on_zoom) callbacks_.on_zoom(1);
            break;
        case 23:
            if (callbacks_.on_zoom) callbacks_.on_zoom(-1);
            break;
        case 24:
            if (callbacks_.on_zoom) callbacks_.on_zoom(0);
            break;
        case 40:
            if (callbacks_.on_find) callbacks_.on_find(false);
            break;
        case 41:
            if (callbacks_.on_find) callbacks_.on_find(true);
            break;
        case 25:
            if (callbacks_.on_outline) callbacks_.on_outline();
            break;
        case 26:
            if (callbacks_.on_navigate) callbacks_.on_navigate(-1);
            break;
        case 27:
            if (callbacks_.on_navigate) callbacks_.on_navigate(1);
            break;
        case 28:
            if (callbacks_.on_theme) callbacks_.on_theme();
            break;
        case 29:
            if (callbacks_.on_config) callbacks_.on_config();
            break;
        case 31:
            if (callbacks_.on_palette) callbacks_.on_palette();
            break;
        case 32:
            if (callbacks_.on_reading_mode) callbacks_.on_reading_mode();
            break;
        case 33:
            if (callbacks_.on_files) callbacks_.on_files();
            break;
        case kSelectAll:
        case kLangEs:
        case kLangEn:
        case kLangSystem:
        case kSplit:
        case kAutosave:
        case kSpellOff:
        case kCopyHtml:
        case kFolderSearch:
        case kFocus:
        case kTypewriter:
        case kLive:
        case kTable + 0:
        case kTable + 1:
        case kTable + 2:
        case kTable + 3:
        case kTable + 4:
        case kTable + 5:
        case kTable + 6:
        case kTable + 7:
        case kTable + 8:
        case kTable + 9:
        case kThemeSystem:
        case kThemeLight:
        case kThemeDark:
        case kNextTab:
        case kPreviousTab:
        case kNextHeading:
        case kPreviousHeading:
        case kGoToHeading:
        case kShortcuts:
        case kInsertImage:
        case kInsertTable:
        case kInsertCode:
        case kInsertFormula:
        case kInsertDiagram:
            if (callbacks_.on_command) callbacks_.on_command(id);
            break;
        case 34:
            if (callbacks_.on_clear_recent) callbacks_.on_clear_recent();
            break;
        case 35:
            if (callbacks_.on_toggle_serif) callbacks_.on_toggle_serif();
            break;
        case 60:
        case 61:
        case 62:
        case 63:
        case 64:
        case 65:
        case 66:
        case 67:
        case 68:
            if (callbacks_.on_format) callbacks_.on_format(id - 60);
            break;
        case 30:
            if (callbacks_.on_about) callbacks_.on_about();
            break;
        default:
            // IDs >= 100 = recent files.
            if (id >= 100 && id < kSpellFirst && callbacks_.on_open_recent) {
                callbacks_.on_open_recent(static_cast<size_t>(id - 100));
            }
            break;
    }
}

bool CustomMenu::handle_click(float x, float y, float /*window_width*/) {
    if (y < kMenubarHeight) {
        const int title = title_at(x, y);
        const bool same = title == active_dropdown_;
        close_dropdown();
        if (title >= 0 && !same) {
            open(title);
        }
        return title >= 0;
    }
    if (active_dropdown_ < 0) {
        return false;
    }
    if (const int child = subitem_at(x, y); child >= 0) {
        activate(submenu_items()[static_cast<size_t>(child)].id);
        return true;
    }
    const int item = item_at(x, y);
    if (item >= 0) {
        const Item& chosen =
            menus_[static_cast<size_t>(active_dropdown_)].items[static_cast<size_t>(item)];
        if (chosen.children.empty()) {
            activate(chosen.id);
        } else {
            submenu_ = item;
        }
    } else if (!dropdown_rect().contains(x, y) && !submenu_rect().contains(x, y)) {
        close_dropdown();  // without the click reaching the content
    }
    return true;
}

void CustomMenu::close_dropdown() {
    active_dropdown_ = -1;
    hover_item_ = -1;
    submenu_ = -1;
    sub_hover_ = -1;
}

bool CustomMenu::handle_mouse_move(float x, float y) {
    if (active_dropdown_ < 0) {
        return false;
    }
    const int title = title_at(x, y);
    if (title >= 0 && title != active_dropdown_) {
        open(title);
        return true;
    }
    const int before_item = hover_item_;
    const int before_sub = sub_hover_;
    const int before_open = submenu_;
    if (submenu_ >= 0 && submenu_rect().contains(x, y)) {
        sub_hover_ = subitem_at(x, y);
        hover_item_ = submenu_;
    } else {
        sub_hover_ = -1;
        hover_item_ = item_at(x, y);
        // The submenu follows the item; outside the list it stays as it is.
        if (hover_item_ >= 0) {
            const auto& items = menus_[static_cast<size_t>(active_dropdown_)].items;
            submenu_ = items[static_cast<size_t>(hover_item_)].children.empty() ? -1 : hover_item_;
        }
    }
    return before_item != hover_item_ || before_sub != sub_hover_ || before_open != submenu_;
}

void CustomMenu::handle_key(Key key) {
    if (active_dropdown_ < 0) {
        return;
    }
    // Inside a submenu the arrows move through it.
    const bool nested = submenu_ >= 0 && sub_hover_ >= 0;
    const auto& items =
        nested ? submenu_items() : menus_[static_cast<size_t>(active_dropdown_)].items;
    int& hover = nested ? sub_hover_ : hover_item_;
    const int count = static_cast<int>(items.size());
    const int menus = static_cast<int>(menus_.size());
    switch (key) {
        case Key::Up:
        case Key::Down: {
            const int way = key == Key::Down ? 1 : -1;
            int at = hover >= 0 ? hover : (way > 0 ? -1 : count);
            for (int tried = 0; tried < count; ++tried) {
                at = (at + way + count) % count;
                if (selectable(items[static_cast<size_t>(at)])) {
                    hover = at;
                    if (!nested) {
                        submenu_ = -1;
                    }
                    break;
                }
            }
            break;
        }
        case Key::Left:
            if (submenu_ >= 0) {
                submenu_ = -1;
                sub_hover_ = -1;
                break;
            }
            open((active_dropdown_ + menus - 1) % menus);
            break;
        case Key::Right:
            if (!nested && hover_item_ >= 0 &&
                !items[static_cast<size_t>(hover_item_)].children.empty()) {
                submenu_ = hover_item_;
                sub_hover_ = selectable(submenu_items().front()) ? 0 : -1;
                break;
            }
            open((active_dropdown_ + 1) % menus);
            break;
        case Key::Activate:
            if (hover >= 0) {
                const Item& chosen = items[static_cast<size_t>(hover)];
                if (chosen.children.empty()) {
                    activate(chosen.id);
                } else {
                    submenu_ = hover_item_;
                    sub_hover_ = selectable(submenu_items().front()) ? 0 : -1;
                }
            }
            break;
        case Key::Close:
            close_dropdown();
            break;
    }
}

void CustomMenu::update_recent_menu(const std::vector<std::string>& paths) {
    recent_paths_ = paths;
    if (recent_submenu_index_ < 0 || recent_submenu_index_ >= static_cast<int>(menus_.size())) {
        return;
    }
    auto& items = menus_[static_cast<size_t>(recent_submenu_index_)].items;
    const auto recent = std::ranges::find(items, "Recientes", &Item::label);
    if (recent == items.end()) {
        return;
    }
    const std::string home = platform::home_folder().string();
    recent->children.clear();
    for (size_t i = 0; i < paths.size(); ++i) {
        const size_t slash = paths[i].find_last_of("/\\");
        const std::string name = slash == std::string::npos ? paths[i] : paths[i].substr(slash + 1);
        std::string folder = slash == std::string::npos ? std::string() : paths[i].substr(0, slash);
        if (!home.empty() && folder.starts_with(home)) {
            folder.replace(0, home.size(), "~");
        }
        // Of a long path the end is what matters.
        if (folder.size() > 40) {
            size_t from = folder.size() - 38;
            while (from < folder.size() &&
                   (static_cast<unsigned char>(folder[from]) & 0xC0U) == 0x80U) {
                ++from;
            }
            folder = "\xE2\x80\xA6" + folder.substr(from);
        }
        recent->children.push_back({name, folder, static_cast<int>(100 + i)});
    }
    if (paths.empty()) {
        recent->children.push_back({tr("(vacío)"), "", -1, false});
    } else {
        recent->children.push_back({"", "", -1, true, true});
        recent->children.push_back({tr("Borrar la lista"), "", 34});
    }
}

}  // namespace vellum::ui
