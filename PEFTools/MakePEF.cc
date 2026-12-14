#include <iostream>
#include <string>
#include <map>
#include <vector>
#include <fstream>
#include <set>
#include <algorithm>
#include <string.h>
#include <alloca.h>

#include <assert.h>
#include <stdint.h>
#include <ctype.h>

#include "PEF.h"
#include "PEFPackedData.h"

typedef unsigned bfd_size_type;
typedef unsigned bfd_vma;
#define SYMNMLEN 8
#define PARAMS(x) x
struct bfd_link_hash_entry {};
struct bfd_link_hash_table {};
typedef int bfd;
typedef int asection;
typedef int bfd_boolean;
typedef char bfd_byte;

#define AOUTHDR external_aouthdr
#include "rs6000.h"

bool verboseFlag = false;
std::set<std::string> weakLibs;

inline int getI16(const void *xx)
{
    const unsigned char *x = (const unsigned char*)xx;
    return (x[0] << 8) | x[1];
}

inline int getI32(const void *xx)
{
    const unsigned char *x = (const unsigned char*)xx;
    return (x[0] << 24) | (x[1] << 16) | (x[2] << 8) | x[3];
}

inline int getI8(const void *xx)
{
    return *(const unsigned char*)xx;
}

template<typename ch, int n>
inline int get(const ch (&x) [n])
{
    switch(n)
    {
        case 1: return getI8(x);
        case 2: return getI16(x);
        case 4: return getI32(x);
        default: abort();
    }
}

class StringTable
{
    size_t sz = 0;
    std::vector<std::string> strings;

public:
    size_t insert(const std::string& str)
    {
        size_t off = sz;
        strings.push_back(str);
        sz += str.size() + 1;
        return off;
    }
    size_t size() const { return sz; }

    void write(std::ostream& out)
    {
        if(verboseFlag)
            std::cerr << "strings..." << std::flush;
        for(const auto& str : strings)
            out.write(str.c_str(),str.size()+1);
        if(verboseFlag)
            std::cerr << "done.\n";
    }
};

class ImportLib
{
public:
    std::string path, base, mem;
    std::vector<std::string> imports;
    std::vector<int> xcoffImportIndices;
    std::vector<uint8_t> symClasses;

    std::string pefName;

    int nameOffset;
    bool weak;
    bool allowlibprefix;
    
    std::vector<int> symNameOffsets;
    
    ImportLib(StringTable& stringTable, std::string path, std::string base, std::string mem, bool allowlibprefix)
        : path(path), base(base), mem(mem), weak(false), allowlibprefix(allowlibprefix)
    {
        std::string name = mem.empty() ? base : mem;

        if(name.empty())    // skip initial empty entry
            return;

        if(verboseFlag)
            std::cerr << "XCOFF name \"" << name << '"' << std::endl;

        int dotIndex = name.rfind('.');
        if(dotIndex)
        {
            name = name.substr(0,dotIndex);
            if(!allowlibprefix && name.substr(0,3) == "lib")
                name = name.substr(3);
        }

        if(name.length() > 6)
        {
            if(name.substr(name.length()-6,6) == "__weak")
            {
                name = name.substr(0,name.length()-6);
                weak = true;
            }
        }
        
        if(name.length() > 5)
        {
                // the shared library name has been encoded as hex by MakeImport
                // in order to avoid potential file name issues
                // classic MacOS shared library names are in MacRoman and
                // may contain wierd characters; the shared library name is used
                // as the file name for the archive member, so there can be problems.
            if(name.substr(0,5) == "imp__")
            {
                std::string realName;
                
                int i;
                int n = name.size();
                for(i = 5; i < n && name[i] != '_'; i++)
                    ;
                ++i;
                for(; i + 1 < n && name[i] != '_'; i+=2)
                {
                    char c1 = tolower(name[i]);
                    char c2 = tolower(name[i+1]);
                    assert(isdigit(c1) || (c1 >= 'a' && c1 <= 'f'));
                    assert(isdigit(c2) || (c2 >= 'a' && c2 <= 'f'));
                    int c = (c1 >= 'a' ? c1 - 'a' + 10 : c1 - '0') * 16
                          + (c2 >= 'a' ? c2 - 'a' + 10 : c2 - '0');
                    realName += (char)c;
                }
                name = realName;
            }
        }

        pefName = name;
        if(weakLibs.count(pefName))
            weak = true;

        nameOffset = stringTable.insert(pefName);

        if(verboseFlag)
        {
            std::cerr << "PEF name \"" << pefName << '"';
            if(weak)
                std::cerr << " (weak)";
            std::cerr << " at " << std::hex << nameOffset << std::dec << std::endl;
        }
    }

    void addSym(StringTable& stringTable, const std::string& name, int xcoffIndex,
        uint8_t symclass)
    {
        imports.push_back(name);
        symNameOffsets.push_back(stringTable.insert(name));
        xcoffImportIndices.push_back(xcoffIndex);
        symClasses.push_back(symclass);
    }
};

class ExportTable
{
    std::vector<uint32_t> table;
    size_t power_;

    struct Sym
    {
        uint32_t key;
        PEFExportedSymbol sym;
    };
    std::vector<Sym> symbols;
    std::set<std::string> names;

    uint32_t hash(const std::string& str)
    {
        /* Apple's PEF hash word: a signed accumulator with an
           arithmetic (hash >> 16), so PseudoRotate is
           (x << 1) - (x >> 15 as an arithmetic shift).  Using an
           unsigned accumulator changes the key for every name whose
           hash grows past 0xFFFF, and the BeOS loader then cannot find
           it.  Verified against libbe's export keys. */
        int32_t hash = 0;

        for(unsigned char c : str)
            hash = int32_t(((uint32_t(hash) << 1)
                         - uint32_t(hash >> 16)) ^ c);

        return (uint32_t(str.size()) << 16)
             | (uint32_t(hash ^ (hash >> 16)) & 0xFFFF);
    }

    void build()
    {
        int sz;
        power_ = 0;
        for(sz = 1; sz < 65536; sz *= 2, power_++)
            if(symbols.size() / sz < 10)
                break;
        table.clear();
        table.resize(sz);

        /* BeOS folds the 32-bit export key into the table index with
           (key ^ (key >> power)) & (size - 1).  Grouping by key % size
           puts symbols in chains the loader never visits. */
        auto slotOf = [this, sz](uint32_t key) {
            return (key ^ (key >> power_)) & (sz - 1);
        };
        std::sort(symbols.begin(), symbols.end(),
            [&slotOf](const auto& a, const auto& b) {
                uint32_t sa = slotOf(a.key);
                uint32_t sb = slotOf(b.key);
                if(sa != sb)
                    return sa < sb;
                /* The loader stops scanning a chain at the first key
                   greater than the one it is looking for, so entries in
                   a bucket must be ordered by key as well. */
                return a.key < b.key;
            });

        for(const auto& sym : symbols)
            table[slotOf(sym.key)] += 1 << 18;
        
        int off = 0;

        for(auto& slot : table)
        {
            slot |= off;
            off += slot >> 18;
        }
    }
public:

    void addExport(StringTable& stringTable, const std::string& name,
        uint32_t value, int16_t section,
        int pefClass = kPEFTVectorSymbol)
    {
        /* -bexpall and the ctor/EH scans can name the same symbol. */
        if(!names.insert(name).second)
            return;
        uint32_t classAndName = (uint32_t(pefClass) << 24) | stringTable.insert(name);
        symbols.push_back({hash(name), {classAndName, value, section}});
    }

    size_t power()
    {
        if(table.empty())
            build();
        return power_;
    }

    size_t count()
    {
        if(table.empty())
            build();
        return symbols.size();
    }

    size_t size()
    {
        if(table.empty())
            build();
        return 4 * table.size() + 14 * symbols.size();
    }

    void write(std::ostream& out)
    {
        if(verboseFlag)
            std::cerr << "exports..." << std::flush;
        for(auto& key : table)
            eswap(&key);
        for(auto& sym : symbols)
        {
            eswap(&sym.key);
            eswap(&sym.sym);
        }

        out.write((char*)table.data(), 4 * table.size());
        for(auto& sym : symbols)
            out.write((char*)&sym.key, 4);
        for(auto& sym : symbols)
            out.write((char*)&sym.sym, 10);
        if(verboseFlag)
            std::cerr << "done.\n";
    }
};

void mkpef(const std::string& inFn, const std::string& outFn, const bool isBeOS,
           const bool isShared = false, const bool packData = false)
{
    std::ifstream in(inFn, std::ios::binary);

    external_filehdr xcoffHeader;
    external_aouthdr aoutHeader;

    in.read((char*) &xcoffHeader, sizeof(xcoffHeader));
    assert((size_t)get(xcoffHeader.f_opthdr) >= sizeof(aoutHeader));
    in.read((char*)&aoutHeader, sizeof(aoutHeader));
    in.seekg(get(xcoffHeader.f_opthdr) - sizeof(aoutHeader),std::ios_base::cur);

    /* Descriptor offsets for the optional shared-library init/term
       entry points, found in the XCOFF symbol table below.  */
    int sharedInitOffset = -1;
    int sharedTermOffset = -1;
    
    if(verboseFlag)
    {
        std::cerr << "flags: " << std::hex << get(xcoffHeader.f_flags) << std::dec << std::endl;
        std::cerr << "symptr: " << get(xcoffHeader.f_symptr) << std::endl;
        std::cerr << "nsyms: " << get(xcoffHeader.f_nsyms) << std::endl;
    }


    std::map<std::string,external_scnhdr> xcoffSections;
    std::map<std::string, int> xcoffSectionNumbers;

    int nSections = get(xcoffHeader.f_nscns);
    for(int i=0;i<nSections;i++)
    {
        external_scnhdr xcoffSection;
                
        in.read((char*) &xcoffSection, sizeof(xcoffSection));

        if(verboseFlag)
        {
            std::cerr << "section: " << xcoffSection.s_name << std::endl;
            std::cerr << "  at: " << get(xcoffSection.s_scnptr) << std::endl;
            std::cerr << "  sz: " << get(xcoffSection.s_size) << std::endl;
        }
        xcoffSections[xcoffSection.s_name] = xcoffSection;
        xcoffSectionNumbers[xcoffSection.s_name] = i+1;
    }
    
    StringTable stringTable;
    ExportTable exports;

    std::vector<ImportLib> importLibs;
    std::vector<int> importedSymbolIndices;
    int totalImportedSyms = 0;

    std::vector<unsigned short> relocInstructions;

    {
        external_scnhdr xcoffLoaderSection = xcoffSections[".loader"];
        external_ldhdr xcoffLoaderHeader;

        std::vector<char> loaderSection(get(xcoffLoaderSection.s_size));
        char * loaderSectionPtr = &loaderSection[0];
        in.seekg(get(xcoffLoaderSection.s_scnptr));
        in.read(loaderSectionPtr, get(xcoffLoaderSection.s_size));
        
        xcoffLoaderHeader = *(external_ldhdr*)loaderSectionPtr;

        char *p = loaderSectionPtr + get(xcoffLoaderHeader.l_impoff);
        for(int i=0; i<get(xcoffLoaderHeader.l_nimpid); i++)
        {
            std::string path = p;
            p += strlen(p) + 1;
            std::string base = p;
            p += strlen(p) + 1;
            std::string mem = p;
            p += strlen(p) + 1;
            importLibs.push_back(ImportLib(stringTable,path,base,mem,isBeOS));
            if(verboseFlag)
                std::cerr << "Import: " << path << ", " << base << ", " << mem << '\n';
        }

        external_ldsym *syms = (external_ldsym*) (loaderSectionPtr + sizeof(external_ldhdr));
        for(int i=0; i<get(xcoffLoaderHeader.l_nsyms); i++)
        {
            std::string name;
            external_ldsym& sym = syms[i];

            if(get(sym._l._l_l._l_zeroes) == 0)
            {
                name = loaderSectionPtr + get(xcoffLoaderHeader.l_stoff)
                                        + get(sym._l._l_l._l_offset);
            }
            else
                name = sym._l._l_name;
            if(verboseFlag)
                std::cerr << "Loader Symbol: " << name << std::endl;
            
            if((get(sym.l_smtype) & 0xF8) == 0x40 /*L_IMPORT*/)
            {
                assert((get(sym.l_smtype) & 3) == 0 /*XTY_ER*/);
                if(verboseFlag)
                    std::cerr << "... from file: " << get(sym.l_ifile) << std::endl;
                importLibs[get(sym.l_ifile)].addSym(stringTable, name, i,
                    get(sym.l_smclas));
            }
            else if((get(sym.l_smtype) & 0xF8) == 0x10 /*L_EXPORT*/)
            {
                /* Export a defined symbol.  XCOFF values are absolute
                   VMAs while PEF export values are section-relative, and
                   the PEF section index is 0 for code and 1 for data.  A
                   function is exported through its descriptor in .data
                   (XMC_DS), which the loader exposes as a TVector.  */
                std::string sectionName;
                for(auto& entry : xcoffSectionNumbers)
                    if(entry.second == get(sym.l_scnum))
                    {
                        sectionName = entry.first;
                        break;
                    }
                uint32_t value = get(sym.l_value);
                auto section = xcoffSections.find(sectionName);
                if(section != xcoffSections.end())
                    value -= get(section->second.s_vaddr);
                int pefSection = (sectionName == ".data"
                                  || sectionName == ".bss") ? 1 : 0;
                int symclass = get(sym.l_smclas);
                int pefClass = (symclass == 10) ? kPEFTVectorSymbol
                             : (symclass == 0) ? kPEFCodeSymbol
                             : kPEFDataSymbol;
                if(verboseFlag)
                    std::cerr << "... exported from section " << sectionName
                              << " offset " << value << " class " << pefClass
                              << ".\n";
                exports.addExport(stringTable, name, value, pefSection,
                                  pefClass);
            }
        }
        /* GCC emits one _GLOBAL__I_<prio>_<name> function per
           translation unit.  BeOS has no linker initfini support, so
           export them from the XCOFF symbol table; the startup code
           calls every exported initialiser.  The symbol without a
           leading dot is the function descriptor in .data. */
        if (get(xcoffHeader.f_symptr) != 0 && get(xcoffHeader.f_nsyms) > 0)
        {
            std::streamoff symptr = get(xcoffHeader.f_symptr);
            size_t nsyms = get(xcoffHeader.f_nsyms);
            std::vector<char> symtab(nsyms * 18);
            in.seekg(symptr);
            in.read(symtab.data(), symtab.size());
            char sizeBytes[4];
            in.seekg(symptr + nsyms * 18);
            in.read(sizeBytes, 4);
            uint32_t strtabSize = getI32(sizeBytes);
            std::vector<char> strtab(strtabSize);
            in.seekg(symptr + nsyms * 18);
            in.read(strtab.data(), strtab.size());

            int dataSection = xcoffSectionNumbers[".data"];
            std::set<std::string> exportedCtors;
            auto is_unwind_export = [](const std::string &name) {
                return name.find("_Unwind") == 0
                    || name.find("__register_frame") == 0
                    || name.find("__deregister_frame") == 0
                    || name.find("__frame_state") == 0
                    || name.find("__cxa_") == 0
                    || name.find("__gxx_") == 0
                    || name.find("__beos_") == 0;
            };
            for (size_t i = 0; i < nsyms; )
            {
                external_syment sym;
                memcpy(&sym, &symtab[i * 18], 18);
                std::string name;
                if (getI32(sym.e.e.e_zeroes) == 0)
                {
                    uint32_t offset = getI32(sym.e.e.e_offset);
                    if (offset < strtabSize)
                        name = &strtab[offset];
                }
                else
                {
                    char buf[9] = {0};
                    memcpy(buf, sym.e.e_name, 8);
                    name = buf;
                }
                int section = (short)getI16(sym.e_scnum);
                uint8_t storage_class = (uint8_t) symtab[i * 18 + 16];
                if (section > 0 && section == dataSection)
                {
                    if (name == "beos_lib_init")
                        sharedInitOffset = getI32(sym.e_value);
                    else if (name == "beos_lib_term")
                        sharedTermOffset = getI32(sym.e_value);
                }
                if (section > 0
                    && (name.compare(0, 11, "_GLOBAL__I_") == 0
                        || name.compare(0, 11, "_GLOBAL__D_") == 0)
                    && exportedCtors.insert(name).second)
                {
                    /* PEF section indexes are 1-based: code 1, data 2. */
                    int pefSection = (section == dataSection) ? 1 : 0;
                    exports.addExport(stringTable, name, getI32(sym.e_value),
                                      pefSection);
                    if (verboseFlag)
                        std::cerr << "export constructor " << name << "\n";
                }
                else if (section > 0
                         && name.compare(0, 11, "_GLOBAL__F_") == 0
                         && exportedCtors.insert(name).second)
                {
                    /* DWARF EH frame region emitted through collect2;
                       the startup code registers each one with
                       __register_frame. */
                    int pefSection = (section == dataSection) ? 1 : 0;
                    exports.addExport(stringTable, name, getI32(sym.e_value),
                                      pefSection, kPEFDataSymbol);
                    if (verboseFlag)
                        std::cerr << "export eh frame " << name << "\n";
                }
                else if (section > 0
                         && storage_class == 2
                         && is_unwind_export(name)
                         && exportedCtors.insert(name).second)
                {
                    /* A shared unwinder PEF must export the function
                       descriptors (names without a leading dot).
                       libgcc marks these symbols hidden, so the normal
                       loader export table omits them. */
                    int pefSection = (section == dataSection) ? 1 : 0;
                    exports.addExport(stringTable, name, getI32(sym.e_value),
                                      pefSection);
                    if (verboseFlag)
                        std::cerr << "export shared runtime " << name << "\n";
                }
                i += 1 + (uint8_t)sym.e_numaux[0];
            }
        }

        importedSymbolIndices.resize(get(xcoffLoaderHeader.l_nsyms));
        {
            int symbolIndex = 0;
            for(auto& importLib : importLibs)
                for(auto xcoffImportIndex : importLib.xcoffImportIndices)
                    importedSymbolIndices[xcoffImportIndex] = symbolIndex++;

            totalImportedSyms = symbolIndex;
        }

        int xcoffDataSecNumber = xcoffSectionNumbers[".data"];

        external_ldrel *rels = (external_ldrel*) (loaderSectionPtr + sizeof(external_ldhdr) + get(xcoffLoaderHeader.l_nsyms) * sizeof(external_ldsym));
        for(int i=0; i<get(xcoffLoaderHeader.l_nreloc); i++)
        {
            external_ldrel& rel = rels[i];

            if(verboseFlag)
            {
                std::cerr << "[" << i << "] reloc: " << std::hex << get(rel.l_vaddr) << " " << get(rel.l_symndx) << " " << get(rel.l_rtype) << " " << get(rel.l_rsecnm) << "\n";
            }
            assert(get(rel.l_rtype) == 0x1f00);
            assert(get(rel.l_rsecnm) == xcoffDataSecNumber);

            int vaddr = get(rel.l_vaddr);

            relocInstructions.push_back(
                PEFRelocComposeSetPosition_1st(vaddr));
            relocInstructions.push_back(
                PEFRelocComposeSetPosition_2nd(vaddr));
            if(get(rel.l_symndx) == 0)
                relocInstructions.push_back(PEFRelocComposeBySectC(1));
            else if(get(rel.l_symndx) == 1 || get(rel.l_symndx) == 2)
                relocInstructions.push_back(PEFRelocComposeBySectD(1));
            else
            {
                int importIndex = importedSymbolIndices[get(rel.l_symndx) - 3];
                relocInstructions.push_back(
                    PEFRelocComposeLgByImport_1st(importIndex));
                relocInstructions.push_back(
                    PEFRelocComposeLgByImport_2nd(importIndex));
            }
        }
    }
        
    PEFContainerHeader pefHeader;

    memset(&pefHeader,0,sizeof(pefHeader));

    pefHeader.tag1 = kPEFTag1;
    pefHeader.tag2 = kPEFTag2;
    pefHeader.architecture = 'pwpc';
    pefHeader.formatVersion = kPEFVersion;
    pefHeader.sectionCount = 3; // .text, .data, .loader
    pefHeader.instSectionCount = 2; // .text, .data

    PEFLoaderInfoHeader loaderInfoHeader;
    memset(&loaderInfoHeader, 0, sizeof(loaderInfoHeader));

    loaderInfoHeader.mainSection = -1;
    loaderInfoHeader.initSection = -1;
    loaderInfoHeader.termSection = -1;

    loaderInfoHeader.mainSection = isShared ? -1 : 1;
    loaderInfoHeader.mainOffset = isShared ? 0 : get(aoutHeader.entry);

    /* BeOS calls these {code, TOC} descriptors after loading and before
       unloading an image.  Section 1 is the data section (the same
       zero-based numbering exported symbols use).  */
    if (isShared && sharedInitOffset >= 0)
    {
        loaderInfoHeader.initSection = 1;
        loaderInfoHeader.initOffset = sharedInitOffset;
    }
    if (isShared && sharedTermOffset >= 0)
    {
        loaderInfoHeader.termSection = 1;
        loaderInfoHeader.termOffset = sharedTermOffset;
    }


    PEFSectionHeader textSectionHeader, dataSectionHeader, loaderSectionHeader;
    memset(&textSectionHeader, 0, sizeof(textSectionHeader));
    memset(&dataSectionHeader, 0, sizeof(dataSectionHeader));
    memset(&loaderSectionHeader, 0, sizeof(loaderSectionHeader));
    
    int textSize = get(xcoffSections[".text"].s_size);
    textSectionHeader.nameOffset = -1;
    textSectionHeader.defaultAddress = 0;
    textSectionHeader.totalLength = textSize;
    textSectionHeader.unpackedLength = textSize;
    textSectionHeader.containerLength = textSize;
    textSectionHeader.containerOffset = sizeof(PEFContainerHeader) + 3*sizeof(PEFSectionHeader);
    textSectionHeader.sectionKind = kPEFCodeSection;
    textSectionHeader.shareKind = kPEFGlobalShare;
    textSectionHeader.alignment = 2;

    int dataSize = get(xcoffSections[".data"].s_size);
    int bssSize = get(xcoffSections[".bss"].s_size);
    /* The linker aligns .bss inside the tail padding of .data, so its
       virtual address can be lower than .data's size.  Those overlapping
       bytes are padding, not data; copying them would leave a zero
       variable holding a TOC entry.  Start the zero fill at the real
       .bss address, and store the fill in the container because the
       loader does not reliably zero an unpacked section's tail.  */
    int bssOffset = get(xcoffSections[".bss"].s_vaddr)
                  - get(xcoffSections[".data"].s_vaddr);
    if (bssSize <= 0 || bssOffset < 0)
        bssOffset = dataSize;
    int dataInit = (bssOffset < dataSize) ? bssOffset : dataSize;
    int dataStored = dataSize;
    if (bssSize > 0 && bssOffset + bssSize > dataStored)
        dataStored = bssOffset + bssSize;
    /* Materialize the initialized data and the .bss zero fill, then
       optionally replace it with pattern opcodes. */
    std::vector<uint8_t> dataBuffer(dataStored, 0);
    if(dataInit > 0)
    {
        in.seekg(get(xcoffSections[".data"].s_scnptr));
        in.read((char*) dataBuffer.data(), dataInit);
    }
    std::vector<uint8_t> packedData;
    if(packData)
        packedData = PEFPackedDataCompress(dataBuffer.data(), dataBuffer.size());
    bool usePacked = !packedData.empty()
                  && packedData.size() < dataBuffer.size();
    size_t dataContainerSize = usePacked ? packedData.size()
                                         : dataBuffer.size();

    dataSectionHeader.nameOffset = -1;
    dataSectionHeader.defaultAddress = 0;
    dataSectionHeader.totalLength = dataStored;
    dataSectionHeader.unpackedLength = dataStored;
    dataSectionHeader.containerLength = dataContainerSize;
    dataSectionHeader.containerOffset = sizeof(PEFContainerHeader) + 3*sizeof(PEFSectionHeader) + textSize;
    dataSectionHeader.sectionKind = usePacked ? kPEFPatternDataSection
                                              : kPEFUnpackedDataSection;
    dataSectionHeader.shareKind = kPEFProcessShare;
    dataSectionHeader.alignment = 2;

    loaderInfoHeader.importedLibraryCount = importLibs.size()-1;
    loaderInfoHeader.totalImportedSymbolCount = totalImportedSyms;
    loaderInfoHeader.relocSectionCount = 1; // data only
    loaderInfoHeader.relocInstrOffset = sizeof(PEFLoaderInfoHeader)
                                      + sizeof(PEFImportedLibrary)*(importLibs.size()-1)
                                      + sizeof(PEFImportedSymbol)*totalImportedSyms
                                      + sizeof(PEFLoaderRelocationHeader);
    if(verboseFlag)
    {
        std::cerr << "reloc instr offset: " << loaderInfoHeader.relocInstrOffset
            << " = " << sizeof(PEFLoaderInfoHeader)
            << " + " << sizeof(PEFImportedLibrary)*(importLibs.size()-1)
            << " + " << sizeof(PEFImportedSymbol)*totalImportedSyms
            << " + " << sizeof(PEFLoaderRelocationHeader)
            << std::endl;
    }
    loaderInfoHeader.loaderStringsOffset = loaderInfoHeader.relocInstrOffset
                                      + relocInstructions.size() * 2;
    loaderInfoHeader.exportHashOffset = loaderInfoHeader.loaderStringsOffset
                                      + stringTable.size();
    loaderInfoHeader.exportedSymbolCount = exports.count();
    loaderInfoHeader.exportHashTablePower = exports.power();

    PEFLoaderRelocationHeader dataRelocationHeader;
    dataRelocationHeader.sectionIndex = 1;
    dataRelocationHeader.reservedA = 0;
    dataRelocationHeader.relocCount = relocInstructions.size();
    dataRelocationHeader.firstRelocOffset = 0;

    
    loaderSectionHeader.nameOffset = -1;
    loaderSectionHeader.defaultAddress = 0;
    loaderSectionHeader.totalLength = 0;
    loaderSectionHeader.unpackedLength = 0;
    loaderSectionHeader.containerLength = loaderInfoHeader.exportHashOffset + exports.size();
    loaderSectionHeader.containerOffset = sizeof(PEFContainerHeader) + 3*sizeof(PEFSectionHeader)
                                            + textSize + dataContainerSize;
    loaderSectionHeader.sectionKind = kPEFLoaderSection;
    loaderSectionHeader.shareKind = kPEFGlobalShare;
    loaderSectionHeader.alignment = 2;
    
    std::ofstream out(outFn, std::ios::binary);
    if(verboseFlag)
        std::cerr << "Writing Headers..." << std::flush;

    eswap(&pefHeader);
    out.write((char*)&pefHeader, sizeof(pefHeader));
    eswap(&textSectionHeader);
    out.write((char*)&textSectionHeader, sizeof(textSectionHeader));
    eswap(&dataSectionHeader);
    out.write((char*)&dataSectionHeader, sizeof(dataSectionHeader));
    eswap(&loaderSectionHeader);
    out.write((char*)&loaderSectionHeader, sizeof(loaderSectionHeader));
    if(verboseFlag)
        std::cerr << "done.\nCopying text and data..." << std::flush;
    {
        char *buf = new char[textSize];
        
        in.seekg(get(xcoffSections[".text"].s_scnptr));
        in.read(buf, textSize);
        out.write(buf, textSize);
        delete[] buf;
    }
    if(usePacked)
        out.write((const char*) packedData.data(), packedData.size());
    else if(!dataBuffer.empty())
        out.write((const char*) dataBuffer.data(), dataBuffer.size());
    if(verboseFlag)
        std::cerr << "done.\n";
    eswap(&loaderInfoHeader);
    out.write((char*)&loaderInfoHeader, sizeof(loaderInfoHeader));
    
    int firstImportedSymbol = 0;
    
    if(verboseFlag)
        std::cerr << "imports..." << std::flush;
    for(unsigned i=1;i<importLibs.size();i++)
    {
        PEFImportedLibrary impLib;
        memset(&impLib,0,sizeof(impLib));
        impLib.nameOffset = importLibs[i].nameOffset;
        impLib.importedSymbolCount = importLibs[i].imports.size();
        impLib.firstImportedSymbol= firstImportedSymbol;
        firstImportedSymbol += impLib.importedSymbolCount;
        
        if(importLibs[i].weak)
            impLib.options = kPEFWeakImportLibMask;
        
        eswap(&impLib);
        out.write((char*)&impLib, sizeof(impLib));
    }
    for(unsigned i=1;i<importLibs.size();i++)
    {
        for(unsigned j=0;j<importLibs[i].imports.size();j++)
        {
            PEFImportedSymbol sym;
            uint8_t weakflag = importLibs[i].weak ? 0x80 : 0;

            /* XCOFF storage mapping classes: XMC_DS (10) is a function
               descriptor (TVector), XMC_PR (0) is code, everything else
               is data.  The loader uses this class to search the right
               symbol table. */
            uint8_t symclass = importLibs[i].symClasses[j];
            uint8_t pefclass = (symclass == 10) ? kPEFTVectorSymbol
                             : (symclass == 0) ? kPEFCodeSymbol
                             : kPEFDataSymbol;
            sym.classAndName = PEFComposeImportedSymbol(weakflag | pefclass,
                                    importLibs[i].symNameOffsets[j]);
            eswap(&sym);
            out.write((char*)&sym, sizeof(sym));
        }
    }
    if(verboseFlag)
        std::cerr << "done.\n";
    
    if(verboseFlag)
        std::cerr << "relocations..." << std::flush;
    eswap(&dataRelocationHeader);
    out.write((char*)&dataRelocationHeader, sizeof(dataRelocationHeader));
    for(unsigned i=0;i<relocInstructions.size();i++)
    {
        short insn = relocInstructions[i];
        eswap(&insn, "s");
        out.write((char*)&insn, sizeof(insn));
    }
    if(verboseFlag)
        std::cerr << "done.\n";

    stringTable.write(out);
    
    exports.write(out);
}

int main (int argc, char * const argv[]) {
    bool hadInput = false;
    std::string inputFn;
    bool hadOutput = false;
    std::string outputFn = "";
    bool isBeOS = false;
    bool isShared = false;
    bool packData = false;
    
    for(int i=1;i<argc;i++)
    {
        std::string arg = argv[i];
        if(arg == "-v")
        {
            verboseFlag = true;
            continue;
        }
        if(arg=="-beos")
            isBeOS = true;
        else if(arg=="-shared")
            isShared = true;
        else if(arg=="-pack")
            packData = true;
        else if(arg == "-weak")
        {
            i++;
            if(i >= argc)
            {
                std::cerr << "makepef: -weak requires an argument.\n";
                return 1;
            }
            weakLibs.insert(argv[i]);
        }
        else if(arg == "-o")
        {
            i++;
            if(i >= argc)
            {
                std::cerr << "makepef: -o requires an argument.\n";
                return 1;
            }
            if(hadOutput)
            {
                std::cerr << "makepef: -o can only be used once.\n";
                return 1;
            }
            outputFn = argv[i];
            hadOutput = true;
        }
        else
        {
            if(hadInput)
            {
                std::cerr << "makepef: can only handle one input file.\n";
                return 1;
            }
            inputFn = argv[i];
            hadInput = true;
        }
    }
    if(!hadInput)
    {
        std::cerr << "makepef: no input file specified.\n";
        return 1;
    }
    
    if(!hadOutput)
    {
        std::cerr << "makepef: no output file specified.\n";
        return 1;
    }
    mkpef(inputFn, outputFn, isBeOS, isShared, packData);
    return 0;
}

