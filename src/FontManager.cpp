#include "FontManager.h"

#include <map>
#include <string>
#include <utility>

#include "Font.h"
#include "RageLog.h"
#include "RageThreads.h"
#include "RageUtil.h"
#include "StdString.h"
#include "global.h"

FontManager* FONT =
    nullptr;  // global and accessible from anywhere in our program

// map from file name to a texture holder
typedef std::pair<std::string, std::string> FontName;
struct FontNameLess {
  bool operator()(const FontName& lhs, const FontName& rhs) const {
    const int path_cmp = CompareNoCase(lhs.first, rhs.first);
    if (path_cmp != 0) {
      return path_cmp < 0;
    }
    return lhs.second < rhs.second;
  }
};
static std::map<FontName, Font*, FontNameLess> g_mapPathToFont;

FontManager::FontManager() {}

FontManager::~FontManager() {
  for (auto i = g_mapPathToFont.begin(); i != g_mapPathToFont.end(); ++i) {
    const FontName& fn = i->first;
    Font* font = i->second;
    if (font->ref_count_ > 0) {
      LOG->Trace(
          "FONT LEAK: '%s', RefCount = %d.", fn.first.c_str(),
          font->ref_count_);
    }
    delete font;
  }
}

Font* FontManager::LoadFont(
    const std::string& font_or_texture_file_path, std::string chars) {
  Font* font;

  CHECKPOINT_M(ssprintf(
      "FontManager::LoadFont(%s).", font_or_texture_file_path.c_str()));
  const FontName new_name(font_or_texture_file_path, chars);
  auto p = g_mapPathToFont.find(new_name);
  if (p != g_mapPathToFont.end()) {
    font = p->second;
    font->ref_count_++;
    return font;
  }

  Font* f = new Font;
  f->Load(font_or_texture_file_path, chars);
  g_mapPathToFont[new_name] = f;
  return f;
}

Font* FontManager::CopyFont(Font* font) {
  ++font->ref_count_;
  return font;
}

void FontManager::UnloadFont(Font* fp) {
  CHECKPOINT_M(ssprintf("FontManager::UnloadFont(%s).", fp->path_.c_str()));

  for (auto i = g_mapPathToFont.begin(); i != g_mapPathToFont.end(); ++i) {
    if (i->second != fp) {
      continue;
    }

    ASSERT_M(
        fp->ref_count_ > 0, "Attempting to unload a font with zero ref count!");

    i->second->ref_count_--;

    if (fp->ref_count_ == 0) {
      delete i->second;          // free the texture
      g_mapPathToFont.erase(i);  // and remove the key in the map
    }
    return;
  }

  FAIL_M(ssprintf("Unloaded an unknown font (%p)", static_cast<void*>(fp)));
}

/*
void FontManager::PruneFonts() {
        for( std::map<FontName, Font*>::iterator i = g_mapPathToFont.begin();i
!= g_mapPathToFont.end();) { Font *fp=i->second; if(fp->m_iRefCount==0) { delete
fp; g_mapPathToFont.erase(i); i = g_mapPathToFont.end(); } else {
                        ++i;
                }
        }
}
*/

/*
 * (c) 2001-2003 Chris Danford, Glenn Maynard
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, and/or sell copies of the Software, and to permit persons to
 * whom the Software is furnished to do so, provided that the above
 * copyright notice(s) and this permission notice appear in all copies of
 * the Software and that both the above copyright notice(s) and this
 * permission notice appear in supporting documentation.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
 * THIRD PARTY RIGHTS. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS
 * INCLUDED IN THIS NOTICE BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT
 * OR CONSEQUENTIAL DAMAGES, OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS
 * OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
 * OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
 * PERFORMANCE OF THIS SOFTWARE.
 */
