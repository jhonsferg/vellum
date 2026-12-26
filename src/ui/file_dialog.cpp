// SPDX-License-Identifier: MIT
#include "ui/file_dialog.h"

#include <SDL3/SDL_keycode.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPathBuilder.h"
#include "platform/paths.h"
#include "render/fonts.h"
#include "render/theme.h"
#include "ui/dialog.h"

namespace vellum::ui {

namespace fs = std::filesystem;

namespace {

constexpr float kPad = 18.0F;
constexpr float kRow = 28.0F;
constexpr float kControl = 32.0F;
constexpr size_t kMaxEntries = 5000;

std::string lower(std::string value) {
    for (char& c : value) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return value;
}

// Removes the beginning of what does not fit, without splitting characters.
std::string keep_end(const SkFont& font, std::string value, float room) {
    if (text_width(font, value) <= room) {
        return value;
    }
    const std::string dots = "\xE2\x80\xA6";
    while (!value.empty() && text_width(font, dots + value) > room) {
        size_t n = 1;
        while (n < value.size() && (static_cast<unsigned char>(value[n]) & 0xC0U) == 0x80U) {
            ++n;
        }
        value.erase(0, n);
    }
    return dots + value;
}

fs::path expand(const std::string& text, const fs::path& folder) {
    const fs::path home = platform::home_folder();
    if (!home.empty() && (text == "~" || text.starts_with("~/") || text.starts_with("~\\"))) {
        return text.size() > 2 ? home / text.substr(2) : home;
    }
    const fs::path path(text);
    return (path.is_absolute() ? path : folder / path).lexically_normal();
}

void icon(SkCanvas* canvas, float x, float middle, bool folder, const render::Theme& theme) {
    SkPathBuilder path;
    if (folder) {
        path.moveTo(x, middle - 6.0F)
            .lineTo(x + 5.0F, middle - 6.0F)
            .lineTo(x + 7.0F, middle - 4.0F)
            .lineTo(x + 14.0F, middle - 4.0F)
            .lineTo(x + 14.0F, middle + 6.0F)
            .lineTo(x, middle + 6.0F)
            .close();
        SkPaint paint = fill(theme.chrome_accent_color);
        paint.setAntiAlias(true);
        canvas->drawPath(path.detach(), paint);
    } else {
        path.moveTo(x + 2.0F, middle - 7.0F)
            .lineTo(x + 9.0F, middle - 7.0F)
            .lineTo(x + 12.0F, middle - 4.0F)
            .lineTo(x + 12.0F, middle + 7.0F)
            .lineTo(x + 2.0F, middle + 7.0F)
            .close();
        SkPaint paint = stroke(theme.muted_text_color, 1.2F);
        paint.setAntiAlias(true);
        canvas->drawPath(path.detach(), paint);
    }
}

}  // namespace

FileDialog::FileDialog(Mode mode, std::string title, const fs::path& folder, std::string name,
                       std::vector<std::string> extensions)
    : mode_(mode),
      title_(std::move(title)),
      field_(std::move(name)),
      extensions_(std::move(extensions)) {
    std::error_code error;
    folder_ = fs::absolute(folder, error).lexically_normal();
    if (!fs::is_directory(folder_, error)) {
        folder_ = fs::current_path(error);
    }
    list_folder();
    fade_.start();
}

void FileDialog::list_folder() {
    found_.clear();
    std::error_code error;
    if (folder_.empty()) {
        for (const fs::path& drive : platform::drives()) {
            found_.push_back({drive.string(), true});
        }
        filter();
        return;
    }
    fs::directory_iterator it(folder_, fs::directory_options::skip_permission_denied, error);
    for (; !error && it != fs::directory_iterator() && found_.size() < kMaxEntries;
         it.increment(error)) {
        const std::string name = it->path().filename().string();
        std::error_code ignored;
        const bool folder = it->is_directory(ignored);
        if (!folder && !all_files_ && !extensions_.empty() &&
            std::ranges::find(extensions_, lower(it->path().extension().string())) ==
                extensions_.end()) {
            continue;
        }
        found_.push_back({name, folder});
    }
    std::ranges::sort(found_, [](const Entry& a, const Entry& b) {
        return a.folder != b.folder ? a.folder : lower(a.name) < lower(b.name);
    });
    filter();
}

void FileDialog::filter() {
    // When saving the field is a name; when opening it filters the list.
    const std::string wanted = mode_ == Mode::Open ? lower(field_) : std::string();
    const bool hidden = wanted.starts_with('.');
    shown_.clear();
    for (const Entry& entry : found_) {
        if ((entry.name.starts_with('.') && !hidden) ||
            lower(entry.name).find(wanted) == std::string::npos) {
            continue;
        }
        shown_.push_back(entry);
    }
    selected_ = mode_ == Mode::Open && !shown_.empty() ? 0 : -1;
    scroll_ = 0.0F;
}

void FileDialog::go(const fs::path& folder) {
    std::error_code error;
    if (!fs::is_directory(folder, error)) {
        return;
    }
    // Going up leaves the folder we come from selected.
    show(folder, folder == folder_.parent_path() ? folder_.filename().string() : std::string());
}

void FileDialog::up() {
    if (folder_.empty()) {
        return;
    }
    const fs::path parent = folder_.parent_path();
    std::error_code error;
    // Above the root of a drive or of a network share there are the drives.
    if ((parent == folder_ || !fs::is_directory(parent, error)) && !platform::drives().empty()) {
        show({}, folder_.string());
        return;
    }
    go(parent);
}

void FileDialog::show(const fs::path& folder, const std::string& selected) {
    folder_ = folder;
    if (mode_ == Mode::Open) {
        field_.clear();
    }
    confirm_.clear();
    list_folder();
    for (size_t i = 0; i < shown_.size(); ++i) {
        if (shown_[i].folder && shown_[i].name == selected) {
            selected_ = static_cast<int>(i);
            reveal();
        }
    }
}

void FileDialog::select(int index) {
    if (index < 0 || std::cmp_greater_equal(index, shown_.size())) {
        return;
    }
    selected_ = index;
    confirm_.clear();
    if (mode_ == Mode::Save && !shown_[static_cast<size_t>(index)].folder) {
        field_ = shown_[static_cast<size_t>(index)].name;
    }
    reveal();
}

void FileDialog::reveal() {
    if (selected_ < 0 || list_height_ <= 0.0F) {
        return;
    }
    const float top = static_cast<float>(selected_) * kRow;
    scroll_ = std::clamp(scroll_, std::max(top + kRow - list_height_, 0.0F), top);
}

std::optional<std::string> FileDialog::accept() {
    const Entry* entry = selected_ >= 0 ? &shown_[static_cast<size_t>(selected_)] : nullptr;
    const bool typed_path = field_.find_first_of("/\\") != std::string::npos ||
                            field_.starts_with('~') || field_ == "..";
    std::error_code error;
    if (mode_ == Mode::Open) {
        const fs::path path = typed_path         ? expand(field_, folder_)
                              : entry != nullptr ? folder_ / entry->name
                                                 : fs::path();
        if (path.empty()) {
            return std::nullopt;
        }
        if (fs::is_directory(path, error)) {
            go(path);
            return std::nullopt;
        }
        return fs::is_regular_file(path, error) ? std::optional(path.string()) : std::nullopt;
    }
    if (field_.empty() || (entry != nullptr && entry->folder && !typed_path)) {
        if (entry != nullptr && entry->folder) {
            go(folder_ / entry->name);
        }
        return std::nullopt;
    }
    const fs::path path = expand(field_, folder_);
    if (fs::is_directory(path, error)) {
        field_.clear();
        go(path);
        return std::nullopt;
    }
    if (!fs::is_directory(path.parent_path(), error)) {
        return std::nullopt;
    }
    if (fs::exists(path, error) && confirm_ != path.string()) {
        confirm_ = path.string();
        return std::nullopt;
    }
    return path.string();
}

const char* FileDialog::accept_label() const {
    if (mode_ == Mode::Open) {
        return tr("Abrir");
    }
    return confirm_.empty() ? tr("Guardar") : tr("Reemplazar");
}

FileDialog::Layout FileDialog::layout(float width, float height) const {
    const float wide = std::min(660.0F, width - 24.0F);
    const float tall = std::min(540.0F, height - 24.0F);
    Layout out;
    out.box = SkRect::MakeXYWH((width - wide) / 2.0F, (height - tall) / 2.0F, wide, tall);
    const float left = out.box.left() + kPad;
    const float inner = wide - (2.0F * kPad);
    out.up = SkRect::MakeXYWH(left, out.box.top() + 50.0F, kControl, kControl);
    out.path =
        SkRect::MakeXYWH(left + kControl + 8.0F, out.up.top(), inner - kControl - 8.0F, kControl);
    const float footer = out.box.bottom() - kPad - kControl;
    out.field = SkRect::MakeXYWH(left, footer - kControl - 14.0F, inner, kControl);
    out.list =
        SkRect::MakeLTRB(left, out.up.bottom() + 10.0F, left + inner, out.field.top() - 10.0F);
    const float accept = button_width(tr("Reemplazar"));
    const float cancel = button_width(tr("Cancelar"));
    out.accept = SkRect::MakeXYWH(left + inner - accept, footer, accept, kControl);
    out.cancel = SkRect::MakeXYWH(out.accept.left() - 8.0F - cancel, footer, cancel, kControl);
    out.all = SkRect::MakeXYWH(left, footer, 170.0F, kControl);
    return out;
}

std::optional<std::string> FileDialog::handle(const platform::InputEvent& event, float width,
                                              float height) {
    using platform::InputEventType;
    const Layout at = layout(width, height);
    list_height_ = at.list.height();
    const float max_scroll =
        std::max(0.0F, (static_cast<float>(shown_.size()) * kRow) - list_height_);
    const auto row_at = [&](float x, float y) {
        if (!at.list.contains(x, y)) {
            return -1;
        }
        const int row = static_cast<int>((y - at.list.top() + scroll_) / kRow);
        return std::cmp_less(row, shown_.size()) ? row : -1;
    };
    const auto part_at = [&](float x, float y) {
        if (at.up.contains(x, y)) {
            return Part::Up;
        }
        if (at.all.contains(x, y) && !extensions_.empty()) {
            return Part::All;
        }
        if (at.cancel.contains(x, y)) {
            return Part::Cancel;
        }
        if (at.accept.contains(x, y)) {
            return Part::Accept;
        }
        return row_at(x, y) >= 0 ? Part::Row : Part::None;
    };

    switch (event.type) {
        case InputEventType::TextInput:
            field_ += event.text;
            confirm_.clear();
            if (mode_ == Mode::Open) {
                filter();
            } else {
                selected_ = -1;
            }
            break;
        case InputEventType::KeyDown: {
            const auto key = static_cast<SDL_Keycode>(event.key_code);
            const int last = static_cast<int>(shown_.size()) - 1;
            const int page = std::max(static_cast<int>(list_height_ / kRow) - 1, 1);
            switch (key) {
                case SDLK_ESCAPE:
                    if (!confirm_.empty()) {
                        confirm_.clear();
                        break;
                    }
                    return std::string();
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    return accept();
                case SDLK_UP:
                    select(std::max(selected_ - 1, 0));
                    break;
                case SDLK_DOWN:
                    select(std::min(selected_ + 1, last));
                    break;
                case SDLK_PAGEUP:
                    select(std::max(selected_ - page, 0));
                    break;
                case SDLK_PAGEDOWN:
                    select(std::min(selected_ + page, last));
                    break;
                case SDLK_BACKSPACE:
                    if (field_.empty()) {
                        up();
                        break;
                    }
                    while (!field_.empty()) {
                        const auto c = static_cast<unsigned char>(field_.back());
                        field_.pop_back();
                        if ((c & 0xC0U) != 0x80U) {
                            break;
                        }
                    }
                    confirm_.clear();
                    if (mode_ == Mode::Open) {
                        filter();
                    }
                    break;
                default:
                    break;
            }
            break;
        }
        case InputEventType::MouseWheel:
            scroll_ = std::clamp(scroll_ - (event.scroll_y * 3.0F * kRow), 0.0F, max_scroll);
            break;
        case InputEventType::MouseMove:
            hover_ = part_at(event.mouse_x, event.mouse_y);
            hover_row_ = row_at(event.mouse_x, event.mouse_y);
            break;
        case InputEventType::MouseButtonDown:
            if (event.mouse_button != 1) {
                break;
            }
            switch (part_at(event.mouse_x, event.mouse_y)) {
                case Part::Up:
                    up();
                    break;
                case Part::All:
                    all_files_ = !all_files_;
                    list_folder();
                    break;
                case Part::Cancel:
                    return std::string();
                case Part::Accept:
                    return accept();
                case Part::Row:
                    select(row_at(event.mouse_x, event.mouse_y));
                    if (event.clicks >= 2) {
                        return accept();
                    }
                    break;
                case Part::None:
                    break;
            }
            break;
        default:
            break;
    }
    return std::nullopt;
}

void FileDialog::draw(SkCanvas* canvas, float width, float height,
                      const render::Theme& theme) const {
    scrim(canvas, width, height);
    const Layout at = layout(width, height);
    begin_fade(canvas, at.box, fade_);
    panel(canvas, at.box, theme);
    const SkFont title = render::ui_font(16.0F, true);
    const SkFont font = render::ui_font(13.0F);
    const SkFont small = render::ui_font(12.0F);
    text(canvas, title_, at.box.left() + kPad, centered_baseline(title, at.box.top() + 28.0F),
         title, theme.heading_color);

    // Up button and current folder.
    highlight(canvas, at.up, hover_ == Part::Up ? theme.hover_color : theme.popup_border_color);
    SkPaint arrow = stroke(theme.heading_color, 1.6F);
    arrow.setAntiAlias(true);
    const float cx = at.up.centerX();
    const float cy = at.up.centerY();
    canvas->drawLine(cx, cy - 6.0F, cx, cy + 7.0F, arrow);
    canvas->drawLine(cx - 5.0F, cy - 1.0F, cx, cy - 6.0F, arrow);
    canvas->drawLine(cx + 5.0F, cy - 1.0F, cx, cy - 6.0F, arrow);
    text(canvas,
         folder_.empty() ? std::string(tr("Este equipo"))
                         : keep_end(font, folder_.string(), at.path.width() - 8.0F),
         at.path.left() + 4.0F, centered_baseline(font, at.path.centerY()), font,
         theme.muted_text_color);

    canvas->save();
    canvas->clipRect(at.list);
    const auto first = static_cast<size_t>(scroll_ / kRow);
    for (size_t i = first; i < shown_.size(); ++i) {
        const float top = at.list.top() + (static_cast<float>(i) * kRow) - scroll_;
        if (top > at.list.bottom()) {
            break;
        }
        const SkRect row = SkRect::MakeXYWH(at.list.left(), top, at.list.width(), kRow);
        if (std::cmp_equal(i, selected_)) {
            highlight(canvas, row, theme.selection_color);
        } else if (std::cmp_equal(i, hover_row_)) {
            highlight(canvas, row, theme.hover_color);
        }
        icon(canvas, row.left() + 10.0F, row.centerY(), shown_[i].folder, theme);
        text(canvas, shown_[i].name, row.left() + 34.0F, centered_baseline(font, row.centerY()),
             font, theme.text_color);
    }
    if (shown_.empty()) {
        text(canvas, tr("No hay nada que mostrar aquí"), at.list.left() + 10.0F,
             at.list.top() + 22.0F, font, theme.muted_text_color);
    }
    canvas->restore();

    highlight(canvas, at.field, theme.background_color);
    SkPaint edge = stroke(theme.chrome_accent_color, 1.0F);
    edge.setAntiAlias(true);
    canvas->drawRoundRect(at.field, kItemRadius, kItemRadius, edge);
    const float baseline = centered_baseline(font, at.field.centerY());
    float caret = at.field.left() + 10.0F;
    if (field_.empty()) {
        text(
            canvas,
            mode_ == Mode::Open ? tr("Escribe para filtrar, o una ruta") : tr("Nombre del archivo"),
            caret + 6.0F, baseline, font, theme.muted_text_color);
    } else {
        const std::string value = keep_end(font, field_, at.field.width() - 24.0F);
        text(canvas, value, caret, baseline, font, theme.text_color);
        caret += text_width(font, value) + 1.0F;
    }
    canvas->drawRect(
        SkRect::MakeXYWH(caret, at.field.top() + 8.0F, 1.5F, at.field.height() - 16.0F),
        fill(theme.chrome_accent_color));
    spot_ = TextSpot{at.field, caret - at.field.left()};

    if (!confirm_.empty()) {
        text(canvas, tr("Ya existe: se reemplazará"), at.all.left(),
             centered_baseline(small, at.all.centerY()), small, theme.heading_color);
    } else if (!extensions_.empty()) {
        const SkRect check = SkRect::MakeXYWH(at.all.left(), at.all.centerY() - 7.0F, 14.0F, 14.0F);
        highlight(canvas, check, all_files_ ? theme.chrome_accent_color : theme.popup_border_color,
                  3.0F);
        text(canvas, tr("Todos los archivos"), check.right() + 8.0F,
             centered_baseline(small, at.all.centerY()), small,
             hover_ == Part::All ? theme.heading_color : theme.muted_text_color);
    }
    button(canvas, theme, at.cancel, tr("Cancelar"), false, false, hover_ == Part::Cancel);
    button(canvas, theme, at.accept, accept_label(), true, false, hover_ == Part::Accept);
    canvas->restore();
}

}  // namespace vellum::ui
