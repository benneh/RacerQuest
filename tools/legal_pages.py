# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build the one-page licence summary for the menu and the full texts shipped beside it."""

def summary(root):
    text=(root/'notices/ABOUT.txt').read_text(encoding='utf-8-sig')
    # The panel renderer treats these prefixes as selectable menu rows.
    if not text.strip() or any(line.startswith(('>','  ')) for line in text.splitlines()):
        raise ValueError('notices/ABOUT.txt is empty or contains a false menu row')
    return text.encode('utf8')

def full_texts(root):
    sdk=root/'third_party/OpenXR-SDK'
    docs=[
        ('COMPONENTS','notices/CHANGES.txt'),
        ('GNU AGPL v3','LICENSE'),
        ('GNU GPL v3','notices/blender-swe1r/LICENSE'),
        ('GNU GPL v2','notices/swe1r-tools/LICENSE.txt'),
        ('GNU LGPL v2.1','notices/ffmpeg/COPYING.LGPLv2.1'),
        ('MOVIE DECODERS','notices/ffmpeg/README.md'),
        ('HEADPHONE AUDIO','notices/mit-kemar/README.md'),
        ('APACHE 2.0',sdk/'LICENSE'),
        ('JSONCPP',sdk/'src/external/jsoncpp/LICENSE'),
        ('JNIPP',sdk/'src/external/jnipp/LICENSE'),
        ('JNI WRAPPERS',sdk/'LICENSES/BSL-1.0.txt'),
        ('BASIS UNIVERSAL','third_party/basis/NOTICE'),
        ('BASIS UNIVERSAL LICENCE','third_party/basis/LICENSE'),
        ('ZSTANDARD','third_party/basis/zstd/LICENSE'),
        ('ANDROID NDK','notices/android/NOTICE'),
        ('TOOLCHAIN','notices/android/NOTICE.toolchain')]
    parts=[]
    for title,path in docs:
        text=(root/path).read_text(encoding='utf-8-sig',errors='replace').strip('\r\n')
        if not text.strip(): raise ValueError(path)
        parts.append('='*72+'\n'+title+'\n'+'='*72+'\n\n'+text+'\n')
    return '\n'.join(parts).encode('utf8')

def assets(root):
    """Every legal file in the APK, by archive name."""
    return {'assets/legal/about.txt':summary(root),'assets/legal/licences.txt':full_texts(root)}
