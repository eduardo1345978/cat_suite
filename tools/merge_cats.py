# Puts one Cat (the guest) inside another (the host) as a second mode - see Shared/Source/MergedCat.h.
#   python3 tools/merge_cats.py <hostDir> <HostClass> <guestDir> <GuestClass> <GuestEditorClass> "<HOST TAB>" "<GUEST TAB>" <hostRGB> <guestRGB>
import re, sys, os

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
hostDir, H, guestDir, G, GE, hostTab, guestTab, hc, gc = sys.argv[1:10]
hsrc, gsrc = os.path.join(root, hostDir, 'Source'), os.path.join(root, guestDir, 'Source')
rel = os.path.relpath(gsrc, hsrc).replace(os.sep, '/')

def rd(p): return open(p, encoding='utf-8').read()
def wr(p, s): open(p, 'w', encoding='utf-8').write(s)

# 1. the guest's own plug-in entry point is left out when it is built inside the host
p = os.path.join(gsrc, 'PluginProcessor.cpp'); s = rd(p)
if 'CAT_AS_GUEST' not in s:
    m = re.search(r'\n((?:juce::)?AudioProcessor\* JUCE_CALLTYPE createPluginFilter\(\)\s*\{[^}]*\})', s)
    s = s[:m.start(1)] + '#ifndef CAT_AS_GUEST   // (inside another Cat this file is a guest, not a plug-in)\n' + m.group(1) + '\n#endif' + s[m.end(1):]
    wr(p, s)

# 2. the host builds the guest's sources too
p = os.path.join(root, hostDir, 'CMakeLists.txt'); s = rd(p)
if 'CAT_AS_GUEST' not in s:
    gcm = rd(os.path.join(root, guestDir, 'CMakeLists.txt'))
    srcs = re.search(r'SOURCES\s+([^)]*)\)', gcm).group(1).split()
    gname = re.search(r'cat_add_\w+\((\w+)', gcm).group(1)
    hname = re.search(r'cat_add_\w+\((\w+)', s).group(1)
    links = ' '.join(re.findall(r'juce::juce_\w+', gcm))
    rel2 = os.path.relpath(os.path.join(root, guestDir), os.path.join(root, hostDir)).replace(os.sep, '/')
    s += f'''
# {gname} lives inside this Cat as its second mode (Shared/Source/MergedCat.h)
set(_guest ${{CMAKE_CURRENT_SOURCE_DIR}}/{rel2})
cat_plugin_targets(_merged {hname})
foreach(_t IN LISTS _merged)
    target_sources(${{_t}} PRIVATE {' '.join('${_guest}/' + x for x in srcs)})
''' + (f'    target_link_libraries(${{_t}} PRIVATE {links})\n' if links else '') + f'''endforeach()
set_source_files_properties({' '.join('${_guest}/' + x for x in srcs)} PROPERTIES COMPILE_DEFINITIONS CAT_AS_GUEST)
'''
    wr(p, s)

# 3. the host's header: the slot, and its own state functions renamed
p = os.path.join(hsrc, 'PluginProcessor.h'); s = rd(p)
if 'GuestSlot' not in s:
    s = s.replace('#pragma once\n', '#pragma once\n#include "MergedCat.h"\n', 1)
    s = re.sub(r'void getStateInformation \((?:juce::)?MemoryBlock&[^)]*\) override;',
               'void getStateInformation (juce::MemoryBlock&) override;\n    void setStateInformation (const void*, int) override;\n    void hostGetState (juce::MemoryBlock&);\n    void hostSetState (const void*, int);\n    cat::GuestSlot slot;   // the second Cat inside this one', s, 1)
    s = re.sub(r'\n\s*void setStateInformation \(const void\*[^)]*\) override;', '', s, 1)
    wr(p, s)

# 4. the host's processor
p = os.path.join(hsrc, 'PluginProcessor.cpp'); s = rd(p)
if 'slot.guest' not in s:
    s = s.replace('#include "PluginEditor.h"', f'#include "PluginEditor.h"\n#include "{rel}/PluginProcessor.h"\n#include "{rel}/PluginEditor.h"', 1)
    # constructor: make the guest
    m = re.search(rf'\n{H}::{H}\s*\(\)[^{{]*?\{{', s, re.S)
    s = s[:m.end()] + f'\n    slot.guest = std::make_unique<{G}>();' + s[m.end():]
    # prepare
    m = re.search(rf'void {H}::prepareToPlay \(double (\w+), int (\w+)\)\s*\{{', s)
    s = s[:m.end()] + f'\n    slot.prepare (*this, {m.group(1)}, {m.group(2)});' + s[m.end():]
    # process
    m = re.search(rf'void {H}::processBlock \((?:juce::)?AudioBuffer<float>& (\w+), (?:juce::)?MidiBuffer& (\w+)\)\s*\{{', s)
    s = s[:m.end()] + f'\n    if (slot.process (*this, {m.group(1)}, {m.group(2)})) return;   // the second Cat is playing' + s[m.end():]
    # state
    s = s.replace(f'void {H}::getStateInformation', f'void {H}::hostGetState', 1).replace(f'void {H}::setStateInformation', f'void {H}::hostSetState', 1)
    s += f'''
void {H}::getStateInformation (juce::MemoryBlock& dest)
{{
    juce::MemoryBlock own;
    hostGetState (own);
    slot.save (dest, own);
}}

void {H}::setStateInformation (const void* data, int size)
{{
    slot.load (data, size, [this] (const void* d, int n) {{ hostSetState (d, n); }});
}}
'''
    # editor: both screens behind two tabs
    m = re.search(r'std::make_unique<(\w+)> \(\*this\)', s[s.index(f'{H}::createEditor'):])
    he = m.group(1)
    old = f'std::make_unique<{he}> (*this)'
    new = (f'std::make_unique<cat::MergedEditor> (slot, std::make_unique<{he}> (*this), std::make_unique<{GE}> (*static_cast<{G}*> (slot.guest.get())),\n'
           f'                                    "{hostTab}", "{guestTab}", juce::Colour (0xff{hc}), juce::Colour (0xff{gc}))')
    i = s.index(f'{H}::createEditor'); j = s.index(old, i)
    s = s[:j] + new + s[j + len(old):]
    wr(p, s)
print('merged', G, 'into', H)
