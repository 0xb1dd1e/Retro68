#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <utility>
#include <vector>
#include <string>
#include <algorithm>
#include <cstring>
#include <stdexcept>

#include <sys/types.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <fcntl.h>
#include <unistd.h>
#include <assert.h>
#include <stdlib.h>

#include "PEF.h"

#include "ResourceFile.h"

#include <boost/filesystem.hpp>
#include <boost/filesystem/fstream.hpp>

namespace fs = boost::filesystem;


using std::cout;
using std::cerr;
using std::endl;
using std::pair;
using std::make_pair;
using std::vector;
using std::string;
using std::ofstream;
using std::ios_base;
using std::ostream;

bool verboseFlag = false;

struct CFragMember
{
    string   name;
    uint32_t architecture;
    uint8_t  usage;
    char *data;
    uint32_t length;
    
    CFragMember() : architecture(0), usage(0), data(0), length(0) {}
    CFragMember(string n, uint32_t a, uint8_t u, char *d, uint32_t l)
        : name(n), architecture(a), usage(u), data(d), length(l)
    {
    }
};

// Binutils tool prefix; defaults to the classic Mac OS PowerPC toolchain.
// Set MAKEIMPORT_TOOL_PREFIX (e.g. "powerpc-be-beos-") to use another target.
static std::string ToolName(const char *tool)
{
    const char *prefix = getenv("MAKEIMPORT_TOOL_PREFIX");
    return std::string(prefix && *prefix ? prefix : "powerpc-apple-macos-") + tool;
}

void RunCommand(const char *command, std::vector<std::string> args)
{
    std::vector<const char*> ptrs;
    ptrs.push_back(command);
    for(auto& s : args)
        ptrs.push_back(s.c_str());
    ptrs.push_back(NULL);
#if 0
    std::cerr << command;
    for (auto& a : args)
        std::cerr << " " << a;
    std::cerr << std::endl;
#endif

    pid_t pid = fork();
    if(pid == -1)
    {
        perror(command);
        exit(1);
    }

    if(pid)
    {
        int status = 0;
        while(waitpid(pid, &status, 0) == -1 && errno == EINTR)
            ;
        if(!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        {
            std::cerr << command << " failed.\n";
            exit(1);
        }
    }
    else
    {
        execvp(command, const_cast<char *const*>(ptrs.data()));
        perror("exec");
        exit(1);
    }
}

// Name of the archive member that holds the stub for the shared library `name`.
// classic MacOS shared library names are in MacRoman and may contain wierd
// characters; the shared library name is used as the file name for the archive
// member, so there can be problems.
//
// We encode the file name to hex (and add a human readable name).
// MakePEF contains corresponding decoder logic. (BeOS libraries are named
// like their files, e.g. "libroot.so"; the encoding keeps the "lib" prefix and
// the extension that MakePEF would otherwise strip.)
static std::string ImportMemberName(const std::string& name, int index)
{
    std::ostringstream memberNameStream;

    memberNameStream << "imp__";
    for(char c : name)
    {
        if(isalnum(c))
            memberNameStream << c;
    }
    memberNameStream << "_";
    for(char c : name)
    {
        int cc = (unsigned char) c;
        memberNameStream << std::setw(2) << std::setfill('0') << std::hex << cc;
    }
    memberNameStream << "_" << index;
    return memberNameStream.str();
}

// Write an import stub library (an XCOFF shared object with the given exports,
// each a TVector or a data symbol) to `dest`. Used for both a PEF read from a
// file and a plain list of names.
static void WriteImportStub(const vector< pair<string, uint8_t> >& exportedSymbols,
                            fs::path dest, fs::path tmpdir)
{
    fs::path    stub_exp(tmpdir / "__stub.exp"),
                stub_s(tmpdir / "__stub.s"),
                stub_o(tmpdir / "__stub.o");

    {
        fs::ofstream expFile(stub_exp);
        fs::ofstream sFile(stub_s);
        sFile << "\t.toc\n";
        for(size_t i=0; i < exportedSymbols.size(); i++)
        {
            const string& sym = exportedSymbols[i].first;
            if(exportedSymbols[i].second == kPEFTVectorSymbol)
            {
                expFile << sym << endl;
                sFile << ".text" << endl;
                sFile << "\t.globl " << '"' << sym << '"' << endl;
                sFile << "\t.globl " << '"' << '.' << sym << '"' << endl;
                sFile << "\t.csect " << '"' << sym << "[DS]" << '"' << endl;
                sFile << '"' << sym << '"' << ':' << endl;
                sFile << ".long " << '"' << '.' << sym << '"' << ", TOC[tc0], 0" << endl;
                sFile << ".text" << endl;
                sFile << '"' << '.' << sym << '"' << ':' << endl;
                sFile << "\tblr" << endl;
            }
            else if(exportedSymbols[i].second == kPEFDataSymbol)
            {
                expFile << sym << endl;
                sFile << "\t.globl " << '"' << sym << '"' << endl;
                sFile << "\t.csect .data[RW],3" << endl;
                sFile << "\t.align 2" << endl;
                sFile << '"' << sym << '"' << ':' << endl;
                sFile << "\t.long\t42" << endl;
            }
        }
        
        //cerr << "Generating: " << stub_s.string() << " -> " << stub_o.string() << endl;
        RunCommand(ToolName("as").c_str(), std::vector<std::string> {
                       stub_s.string(), "-o", stub_o.string()
                   });
        RunCommand(ToolName("ld").c_str(), std::vector<std::string> {
                       "-shared", "--no-check-sections", "-bexport:" + stub_exp.string(),
                       "-o", dest.string(), stub_o.string()
                   });
    }
}

static string JsonString(const string& value)
{
    std::ostringstream escaped;
    escaped << '"';
    for (unsigned char c : value)
    {
        switch (c)
        {
            case '"': escaped << "\\\""; break;
            case '\\': escaped << "\\\\"; break;
            case '\b': escaped << "\\b"; break;
            case '\f': escaped << "\\f"; break;
            case '\n': escaped << "\\n"; break;
            case '\r': escaped << "\\r"; break;
            case '\t': escaped << "\\t"; break;
            default:
                if (c < 0x20)
                    escaped << "\\u" << std::hex << std::setw(4)
                            << std::setfill('0') << static_cast<unsigned int>(c)
                            << std::dec;
                else
                    escaped << static_cast<char>(c);
        }
    }
    escaped << '"';
    return escaped.str();
}

static string OSTypeString(uint32_t value)
{
    string result(4, '\0');
    result[0] = static_cast<char>(value >> 24);
    result[1] = static_cast<char>(value >> 16);
    result[2] = static_cast<char>(value >> 8);
    result[3] = static_cast<char>(value);
    return result;
}

void MakeImportLibrary(char *pefptr, size_t pefsize, fs::path dest, fs::path tmpdir,
                       ostream *manifest = nullptr, const string& memberName = "",
                       bool manifestOnly = false)
{
    // Read copies so unaligned input and repeated reads are safe.
    auto requireRange = [](size_t offset, size_t length, size_t size) {
        if (offset > size || length > size - offset)
            throw std::runtime_error("Invalid PEF export table range");
    };
    requireRange(0, sizeof(PEFContainerHeader), pefsize);
    PEFContainerHeader containerHeader;
    memcpy(&containerHeader, pefptr, sizeof(containerHeader));
    eswap(&containerHeader);
    if (containerHeader.tag1 != 'Joy!' || containerHeader.tag2 != 'peff')
        throw std::runtime_error("Invalid PEF signature");

    requireRange(kPEFFirstSectionHeaderOffset,
                 size_t(containerHeader.sectionCount) * sizeof(PEFSectionHeader),
                 pefsize);
    PEFSectionHeader loaderHeader = {};
    bool foundLoader = false;
    for (uint16_t i = 0; i < containerHeader.sectionCount; ++i)
    {
        PEFSectionHeader section;
        memcpy(&section, pefptr + kPEFFirstSectionHeaderOffset
                         + size_t(i) * sizeof(section), sizeof(section));
        eswap(&section);
        if (section.sectionKind == kPEFLoaderSection)
        {
            loaderHeader = section;
            foundLoader = true;
        }
    }
    if (!foundLoader)
        throw std::runtime_error("PEF has no loader section");
    requireRange(loaderHeader.containerOffset, loaderHeader.containerLength, pefsize);
    size_t loaderSize = loaderHeader.containerLength;
    requireRange(0, sizeof(PEFLoaderInfoHeader), loaderSize);
    const char *loader = pefptr + loaderHeader.containerOffset;
    PEFLoaderInfoHeader info;
    memcpy(&info, loader, sizeof(info));
    eswap(&info);

    // Export keys follow the hash slots. Their high 16 bits give the exact
    // name length, including for aliases, packed names and padded strings.
    // Adapted from memson/retro68-beos commit 2898e5d9d1.
    if (info.exportHashTablePower >= 32)
        throw std::runtime_error("Invalid PEF export hash power");
    size_t hashSlots = size_t(1) << info.exportHashTablePower;
    size_t keysOffset = info.exportHashOffset;
    requireRange(keysOffset, 0, loaderSize);
    if (hashSlots > (loaderSize - keysOffset) / sizeof(PEFExportedSymbolHashSlot))
        throw std::runtime_error("Truncated PEF export hash table");
    keysOffset += hashSlots * sizeof(PEFExportedSymbolHashSlot);
    size_t count = info.exportedSymbolCount;
    if (count > (loaderSize - keysOffset) / sizeof(PEFExportedSymbolKey))
        throw std::runtime_error("Truncated PEF export key table");
    size_t symbolsOffset = keysOffset + count * sizeof(PEFExportedSymbolKey);
    // Export records occupy ten bytes on disk, independent of host packing.
    if (count > (loaderSize - symbolsOffset) / 10)
        throw std::runtime_error("Truncated PEF export symbol table");
    requireRange(info.loaderStringsOffset, 0, loaderSize);
    if (info.loaderStringsOffset > info.exportHashOffset)
        throw std::runtime_error("Invalid PEF loader string table");
    size_t stringsSize = info.exportHashOffset - info.loaderStringsOffset;

    vector< pair<string, uint8_t> > exportedSymbols;
    for (size_t i = 0; i < count; ++i)
    {
        PEFExportedSymbolKey key;
        memcpy(&key, loader + keysOffset + i * sizeof(key), sizeof(key));
        eswap(&key);
        uint32_t classAndName;
        memcpy(&classAndName, loader + symbolsOffset + 10 * i, sizeof(classAndName));
        eswap(&classAndName);
        size_t length = key >> kPEFHashLengthShift;
        size_t offset = PEFExportedSymbolNameOffset(classAndName);
        requireRange(offset, length, stringsSize);
        if (length == 0)
            continue;
        string name(loader + info.loaderStringsOffset + offset, length);
        if (name.find('\0') != string::npos)
            throw std::runtime_error("NUL in PEF export name");
        exportedSymbols.push_back(make_pair(name, PEFExportedSymbolClass(classAndName)));
    }
    std::sort(exportedSymbols.begin(), exportedSymbols.end());
    exportedSymbols.erase(std::unique(exportedSymbols.begin(), exportedSymbols.end()),
                          exportedSymbols.end());

    if (manifest)
    {
        const string architecture = OSTypeString(containerHeader.architecture);
        for (const auto& symbol : exportedSymbols)
            *manifest << "{\"member\":" << JsonString(memberName)
                      << ",\"architecture\":" << JsonString(architecture)
                      << ",\"class\":" << static_cast<unsigned int>(symbol.second)
                      << ",\"name\":" << JsonString(symbol.first) << "}\n";
        if (!*manifest)
            throw std::runtime_error("Failed writing PEF export manifest");
    }

    if (!manifestOnly)
        WriteImportStub(exportedSymbols, dest, tmpdir);
}

bool MakeImportLibraryPlainPEF(fs::path path, fs::path libname, ostream *manifest,
                               bool manifestOnly)
{
    ResourceFile resFile;
    bool readSuccess = resFile.read(path.string());

    if (!readSuccess)
    {
        std::cerr << "Could not read input file.\n";
        return false;
    }

    std::vector<char> data(resFile.data.begin(), resFile.data.end());

    if (manifestOnly)
    {
        MakeImportLibrary(data.data(), data.size(), fs::path(), fs::path(),
                          manifest, path.filename().string(), true);
        return true;
    }

    fs::path tmpdir = libname.parent_path() / fs::unique_path("makeimport-tmp-%%%%-%%%%-%%%%-%%%%");
    fs::create_directory(tmpdir);

    try
    {
        // No cfrg resource: the library's name is its file name (BeOS: "libroot.so").
        // Wrap the stub in an archive whose member name encodes it, exactly like
        // the classic Mac OS mode below, so that ld finds it with -l and MakePEF
        // writes the right import library name.
        fs::path archiveTmp(tmpdir / "__archive.a");
        fs::path shlib_file(tmpdir / (ImportMemberName(path.filename().string(), 0) + ".o"));
        MakeImportLibrary(data.data(), data.size(), shlib_file, tmpdir,
                          manifest, path.filename().string());
        RunCommand(ToolName("ar").c_str(),
                   std::vector<std::string> { "cq", archiveTmp.string(), shlib_file.string() });
        fs::rename(archiveTmp, libname);
    }
    catch(...)
    {
        fs::remove_all(tmpdir);
        throw;
    }
    fs::remove_all(tmpdir);
    return true;
}

bool MakeImportLibraryMulti(fs::path path, fs::path libname, ostream *manifest,
                            bool manifestOnly)
{
    ResourceFile resFile;
    bool readSuccess = resFile.read(path.string());

    if (!readSuccess)
    {
        std::cerr << "Could not read input file.\n";
        return false;
    }

    std::vector<char> data(resFile.data.begin(), resFile.data.end());

    char *dataPtr = data.data();
    
    std::vector<CFragMember> members;

    if(data.size() < 8 || std::string(data.begin(), data.begin()+8) != "Joy!peff")
    {
        std::cerr << "Not a PEF shared library. Ignoring.\n";
        return false;
    }
    
    if(resFile.resources.resources.find(ResRef("cfrg",0)) == resFile.resources.resources.end())
    {
        std::cerr << "No 'cfrg' resource found.\n";
        exit(1);
    }

    Resource& cfrgRes = resFile.resources.resources[ResRef("cfrg",0)];

    CFragResource *cfrg = (CFragResource *)cfrgRes.getData().data();
    eswap(cfrg);

    CFragResourceMember *member = &(cfrg -> firstMember);

    for(uint16_t i = 0; i < cfrg->memberCount; i++)
    {
        eswap(member);
        string membername =
            string(member->name+1, member->name+1+member->name[0]);
        members.emplace_back(
                membername,
                member->architecture,
                member->usage,
                dataPtr + member->offset,
                member->length);

        member = (CFragResourceMember*)  (((char*)member) + member->memberSize);
    }

    if(!std::any_of(members.begin(), members.end(), [](const auto& member) {
            return member.architecture == 'pwpc' || member.architecture == '\?\?\?\?';
        }))
    {
        std::cerr << "Does not contain a PowerPC variant. Ignoring.\n";
        return false;
    }

    if (manifestOnly)
    {
        for (auto& member : members)
            if (member.architecture == 'pwpc' || member.architecture == '\?\?\?\?')
                MakeImportLibrary(member.data, member.length, fs::path(), fs::path(),
                                  manifest, member.name, true);
        return true;
    }

    fs::path tmpdir = libname.parent_path() / fs::unique_path("makeimport-tmp-%%%%-%%%%-%%%%-%%%%");
    fs::create_directory(tmpdir);
    try
    {
        fs::path archiveTmp(tmpdir / "__archive.a");
        std::vector<string> arArguments { "cq", archiveTmp.string() };

        int memberIndex = 0;
        
        for(auto &member : members)
        {
            string memberName = ImportMemberName(member.name, memberIndex++);
            
            if(member.usage == 0    /* import library */
                || member.usage == 3 /* stub library */)
                ;
            else if(member.usage == 4 /* weak stub library */)
                memberName += "__weak";
            
            if(verboseFlag)
            {
                char archStr[5];
                archStr[0] = member.architecture >> 24;
                archStr[1] = member.architecture >> 16;
                archStr[2] = member.architecture >> 8;
                archStr[3] = member.architecture;
                archStr[4] = 0;
                std::cerr << memberName << " (" << archStr << ")\n";
            }
            
            if(member.architecture == 'pwpc'
                || member.architecture == '\?\?\?\?')
            {

                fs::path shlib_file(tmpdir / (memberName + ".o"));
                MakeImportLibrary(member.data, member.length,
                                    shlib_file, tmpdir, manifest, member.name);
                arArguments.push_back(shlib_file.string());
            }
        }

        RunCommand(ToolName("ar").c_str(), arArguments);
        fs::rename(archiveTmp, libname);
    }
    catch(...)
    {
        fs::remove_all(tmpdir);
        throw;
    }
    fs::remove_all(tmpdir);

    return true;
}

// --from-list: build the import library from a text file instead of a PEF.
// One export per line: "<name> code" (a function) or "<name> data"; blank
// lines and lines starting with '#' are ignored. `libFileName` is the name of
// the shared library as the BeOS loader knows it (for example "libroot.so").
bool MakeImportLibraryFromList(fs::path listFile, const std::string& libFileName, fs::path libname)
{
    std::ifstream in(listFile.string());
    if(!in)
    {
        std::cerr << "Could not read " << listFile.string() << ".\n";
        return false;
    }

    vector< pair<string, uint8_t> > exportedSymbols;
    std::string line;
    int lineNo = 0;
    while(std::getline(in, line))
    {
        ++lineNo;
        std::istringstream ls(line);
        std::string name, kind, extra;
        if(!(ls >> name) || name[0] == '#')
            continue;
        if(!(ls >> kind) || (kind != "code" && kind != "data") || (ls >> extra))
        {
            std::cerr << listFile.string() << ":" << lineNo
                      << ": expected \"<name> code\" or \"<name> data\".\n";
            return false;
        }
        exportedSymbols.push_back( make_pair(name, kind == "code" ? kPEFTVectorSymbol : kPEFDataSymbol) );
    }
    std::sort(exportedSymbols.begin(), exportedSymbols.end());
    exportedSymbols.erase(std::unique(exportedSymbols.begin(), exportedSymbols.end()), exportedSymbols.end());
    if(exportedSymbols.empty())
    {
        std::cerr << listFile.string() << ": no symbols.\n";
        return false;
    }

    fs::path tmpdir = libname.parent_path() / fs::unique_path("makeimport-tmp-%%%%-%%%%-%%%%-%%%%");
    fs::create_directory(tmpdir);

    try
    {
        fs::path archiveTmp(tmpdir / "__archive.a");
        fs::path shlib_file(tmpdir / (ImportMemberName(libFileName, 0) + ".o"));
        WriteImportStub(exportedSymbols, shlib_file, tmpdir);
        RunCommand(ToolName("ar").c_str(),
                   std::vector<std::string> { "cq", archiveTmp.string(), shlib_file.string() });
        fs::rename(archiveTmp, libname);
    }
    catch(...)
    {
        fs::remove_all(tmpdir);
        throw;
    }
    fs::remove_all(tmpdir);
    return true;
}

int main (int argc, char * const argv[])
try
{
    if(argc == 5 && argv[1] == std::string("--from-list"))
        return MakeImportLibraryFromList(argv[2], argv[3], argv[4]) ? 0 : 1;

    if(argc < 3)
    {
        cerr << "Usage: makeimport <peflib> <libname> [--no-cfrg]"
             << " [--exports-jsonl FILE] [--exports-only]" << endl
             << "       makeimport --from-list <exports.txt> <shared-library-name> <libname>" << endl;
        return 1;
    }

    bool noCfrg = false;
    bool manifestOnly = false;
    string manifestPath;
    for (int i = 3; i < argc; ++i)
    {
        if (argv[i] == std::string("--no-cfrg"))
            noCfrg = true;
        else if (argv[i] == std::string("--exports-only"))
            manifestOnly = true;
        else if (argv[i] == std::string("--exports-jsonl") && i + 1 < argc)
            manifestPath = argv[++i];
        else
        {
            cerr << "Unknown or incomplete option: " << argv[i] << endl;
            return 1;
        }
    }

    ofstream manifestFile;
    ostream *manifest = nullptr;
    if (!manifestPath.empty())
    {
        manifestFile.open(manifestPath.c_str());
        if (!manifestFile)
        {
            cerr << "Could not write export manifest " << manifestPath << endl;
            return 1;
        }
        manifest = &manifestFile;
    }
    
    int fd = open(argv[1], O_RDONLY, 0);
    if(fd < 0)
    {
        perror(argv[1]);
        return 1;
    }
    if (manifestOnly && manifestPath.empty())
    {
        cerr << "--exports-only requires --exports-jsonl FILE" << endl;
        return 1;
    }

    if (noCfrg)
    {
        if(!MakeImportLibraryPlainPEF(argv[1], argv[2], manifest, manifestOnly))
            return 1;
    }
    else
    {
        if(!MakeImportLibraryMulti(argv[1], argv[2], manifest, manifestOnly))
            return 1;
    }

    close(fd);
    return 0;
}
catch (const std::exception& error)
{
    cerr << "makeimport: " << error.what() << endl;
    return 1;
}
