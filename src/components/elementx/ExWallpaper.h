#pragma once

#include <string>
#include <vector>

class GfxRenderer;

// Lock-screen wallpapers (Ferramentas > Papeis de parede).
//  - Descanso padrao: 6 built-in photos from the store (Estacao, Via Lactea, Ramo florido, Capim, Arvore, Lenha) embedded in
//    flash as JPEG, written to the SD once and converted like the user's own photos.
//  - Descanso personalizado: the user's own images (BMP/JPG/PNG from any SD folder), kept as a list of paths in
//    /.crosspoint/wallpapers.txt (one per line). JPG/PNG are converted once into cached BMPs under /.crosspoint.
// On every sleep/lock the next image of the active list is shown (sequential), or the same one when rotation is off.
namespace wallpaper {

constexpr const char* kUploadDir = "/wallpaper";  // web-upload target ("Adicionar do aparelho")
constexpr int kBuiltinCount = 6;

const char* builtinName(int i);
// Selected custom images that still exist (missing / unreadable ones are skipped).
std::vector<std::string> selection();
void addToSelection(const std::vector<std::string>& paths);
void removeFromSelection(const std::string& path);
// True while the lock screen uses the user's own images (mode "Minhas imagens" with at least one image).
bool customActive();
// Path of album entry `index` of the custom list ("" when the built-ins are active or out of range).
std::string customPath(int index);
// True when the file lives in a folder only wallpapers use (Store downloads, Wi-Fi uploads): deleting it is safe.
bool ownedFile(const std::string& path);
// Owner's "Excluir": drops the image from the album and its cached conversions; the file itself is deleted only
// when ownedFile() (pictures from the user's own folders stay on the card).
void deleteImage(const std::string& path);
// Display name (file name without extension) of a path.
std::string baseName(const std::string& path);

// Number of images in the active list and the 0-based index shown last (-1 = none yet). The custom list falls back
// to the built-ins when empty.
int activeCount();

// Thumbnail of a custom image / built-in index fitted and centred in the box; converts on first use.
void drawThumb(const GfxRenderer& r, const std::string& path, int x, int y, int w, int h);
void drawBuiltinThumb(const GfxRenderer& r, int index, int x, int y, int w, int h);

// BMP path to show on this lock/sleep (advances the rotation when enabled); "" if nothing could be prepared.
std::string pickForSleep(GfxRenderer& r);
// Full-screen draw of the wallpaper shown last (preview, PIN lock background). false if none.
// Album entry the full-screen preview shows; set before launching it, reset when it closes (-1 = current).
inline int previewIndex = -1;
// index: album entry to show (-1 = the one the lock screen shows now).
bool drawFull(GfxRenderer& r, int index = -1);

}  // namespace wallpaper
