#include "Updater.h"
#include <juce_events/juce_events.h>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <shellapi.h>
#endif

#ifndef BEATRACK_VERSION
 #define BEATRACK_VERSION "0.0.0"
#endif

namespace br
{
static juce::String T (const char* s) { return juce::String::fromUTF8 (s); }
static const char* kApiUrl = "https://api.github.com/repos/Mathlows/BeatRack/releases/latest";
static const char* kUserAgent = "User-Agent: BeatRack-Updater";

juce::String currentVersion() { return BEATRACK_VERSION; }

juce::String platformName()
{
   #if JUCE_WINDOWS
    return "Windows";
   #elif JUCE_MAC
    return "macOS";
   #else
    return "Linux";
   #endif
}

static juce::Array<int> versionParts (juce::String v)
{
    v = v.trim();
    if (v.startsWithIgnoreCase ("v")) v = v.substring (1);
    v = v.upToFirstOccurrenceOf ("-", false, false);
    juce::Array<int> parts;
    for (auto& p : juce::StringArray::fromTokens (v, ".", "")) parts.add (p.getIntValue());
    while (parts.size() < 3) parts.add (0);
    return parts;
}

bool isNewerVersion (const juce::String& candidate, const juce::String& current)
{
    const auto a = versionParts (candidate), b = versionParts (current);
    for (int i = 0; i < juce::jmax (a.size(), b.size()); ++i)
    {
        const int x = i < a.size() ? a[i] : 0, y = i < b.size() ? b[i] : 0;
        if (x != y) return x > y;
    }
    return false;
}

ReleaseInfo parseRelease (const juce::String& json, const juce::String& platform, const juce::String& current)
{
    ReleaseInfo r;
    const auto v = juce::JSON::parse (json);
    if (! v.isObject() || ! v.hasProperty ("tag_name"))
    {
        r.error = v.isObject() && v.hasProperty ("message") ? v["message"].toString() : T("réponse invalide");
        return r;
    }
    r.ok = true;
    r.version = v["tag_name"].toString().trim();
    if (r.version.startsWithIgnoreCase ("v")) r.version = r.version.substring (1);
    r.notes = v["body"].toString();
    r.pageUrl = v["html_url"].toString();
    if (auto* assets = v["assets"].getArray())
        for (auto& a : *assets)
        {
            const auto name = a["name"].toString();
            if (name.endsWithIgnoreCase (".zip") && name.containsIgnoreCase (platform))
            {
                r.assetName = name;
                r.assetUrl = a["browser_download_url"].toString();
            }
        }
    r.isNewer = isNewerVersion (r.version, current);
    return r;
}

//==============================================================================
namespace
{
ReleaseInfo& cache() { static ReleaseInfo r; return r; }
bool& cached() { static bool b = false; return b; }
bool& autoDone() { static bool b = false; return b; }

juce::String fetch (const juce::URL& url, juce::String& error)
{
    auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs (15000)
                    .withNumRedirectsToFollow (5)
                    .withExtraHeaders (juce::String (kUserAgent) + "\r\nAccept: application/vnd.github+json");
    if (auto s = url.createInputStream (opts)) return s->readEntireStreamAsString();
    error = T("pas de connexion à GitHub");
    return {};
}

bool download (const juce::String& url, const juce::File& dest, juce::String& error)
{
    auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs (20000)
                    .withNumRedirectsToFollow (8)
                    .withExtraHeaders (kUserAgent);
    auto in = juce::URL (url).createInputStream (opts);
    if (in == nullptr) { error = T("téléchargement impossible"); return false; }
    dest.deleteFile();
    juce::FileOutputStream out (dest);
    if (! out.openedOk()) { error = T("impossible d'écrire le fichier téléchargé"); return false; }
    out.writeFromInputStream (*in, -1);
    out.flush();
    if (dest.getSize() < 1000) { error = T("fichier téléchargé incomplet"); return false; }
    return true;
}

bool run (const juce::StringArray& args)
{
    juce::ChildProcess p;
    if (! p.start (args, 0)) return false;
    p.waitForProcessToFinish (120000);
    return p.getExitCode() == 0;
}

bool extract (const juce::File& zip, const juce::File& dir)
{
    dir.deleteRecursively();
    dir.createDirectory();
   #if JUCE_MAC
    return run ({ "/usr/bin/ditto", "-x", "-k", zip.getFullPathName(), dir.getFullPathName() });   // garde les permissions
   #else
    juce::ZipFile z (zip);
    return z.getNumEntries() > 0 && z.uncompressTo (dir, true).wasOk();
   #endif
}

// Bundle du plugin chargé (…/BeatRack.vst3 ou …/BeatRack.component)
juce::File loadedBundle()
{
    auto f = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    for (int i = 0; i < 6 && f.exists(); ++i)
    {
        if (f.isDirectory() && (f.hasFileExtension ("vst3") || f.hasFileExtension ("component"))) return f;
        f = f.getParentDirectory();
    }
    return {};
}

// Emplacements à mettre à jour pour un bundle téléchargé (ex. BeatRack.vst3)
juce::Array<juce::File> targetsFor (const juce::File& newBundle)
{
    juce::Array<juce::File> t;
    const auto loaded = loadedBundle();
    if (loaded.exists() && loaded.getFileExtension() == newBundle.getFileExtension()) t.addIfNotAlreadyThere (loaded);
   #if JUCE_MAC
    const auto sub = newBundle.hasFileExtension ("vst3") ? "VST3" : "Components";
    for (auto base : { juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library"), juce::File ("/Library") })
    {
        auto f = base.getChildFile ("Audio/Plug-Ins").getChildFile (sub).getChildFile (newBundle.getFileName());
        if (f.exists()) t.addIfNotAlreadyThere (f);
    }
   #endif
    return t;
}

bool replaceBundle (const juce::File& newBundle, const juce::File& target)
{
   #if JUCE_MAC
    // macOS : un bundle chargé peut être déplacé ; on garde l'ancien à côté le temps de copier
    auto backup = target.getSiblingFile (target.getFileName() + ".old");
    backup.deleteRecursively();
    if (! target.moveFileTo (backup)) return false;
    if (! run ({ "/usr/bin/ditto", newBundle.getFullPathName(), target.getFullPathName() }))
    {
        target.deleteRecursively();
        backup.moveFileTo (target);
        return false;
    }
    run ({ "/usr/bin/xattr", "-cr", target.getFullPathName() });
    backup.deleteRecursively();
    return true;
   #elif JUCE_WINDOWS
    // Windows : la DLL chargée est verrouillée mais peut être renommée
    for (auto& old : target.findChildFiles (juce::File::findFiles, true, "*.old*")) old.deleteFile();
    for (auto& dll : target.findChildFiles (juce::File::findFiles, true, "*.vst3"))
    {
        auto renamed = dll.getSiblingFile (dll.getFileName() + ".old" + juce::String (juce::Random::getSystemRandom().nextInt (100000)));
        if (! dll.moveFileTo (renamed)) return false;
    }
    return newBundle.copyDirectoryTo (target);
   #else
    juce::ignoreUnused (newBundle, target);
    return false;
   #endif
}

#if JUCE_WINDOWS
// Dossier protégé (Program Files) : copie via PowerShell avec demande d'autorisation administrateur
bool replaceElevated (const juce::File& newBundle, const juce::File& target)
{
    auto script = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("BeatRackUpdate.ps1");
    juce::String s;
    s << "$ErrorActionPreference = 'Stop'\r\n"
      << "$t = '" << target.getFullPathName().replace ("'", "''") << "'\r\n"
      << "$n = '" << newBundle.getFullPathName().replace ("'", "''") << "'\r\n"
      << "Get-ChildItem -Path $t -Recurse -File -Filter '*.old*' | Remove-Item -Force -ErrorAction SilentlyContinue\r\n"
      << "Get-ChildItem -Path $t -Recurse -File -Filter '*.vst3' | ForEach-Object { Rename-Item $_.FullName ($_.Name + '.old' + (Get-Random)) }\r\n"
      << "robocopy $n $t /E /NFL /NDL /NJH /NJS /NP | Out-Null\r\n"
      << "if ($LASTEXITCODE -ge 8) { exit 1 }\r\n"
      << "exit 0\r\n";
    if (! script.replaceWithText (s)) return false;

    const auto params = "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + script.getFullPathName() + "\"";
    SHELLEXECUTEINFOW info {};
    info.cbSize = sizeof (info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = L"powershell.exe";
    info.lpParameters = params.toWideCharPointer();
    info.nShow = SW_HIDE;
    if (! ShellExecuteExW (&info) || info.hProcess == nullptr) return false;   // autorisation refusée
    WaitForSingleObject (info.hProcess, 120000);
    DWORD code = 1;
    GetExitCodeProcess (info.hProcess, &code);
    CloseHandle (info.hProcess);
    return code == 0;
}
#endif

void post (std::function<void()> f) { juce::MessageManager::callAsync (std::move (f)); }
} // namespace

namespace Updater
{
const ReleaseInfo* lastResult() { return cached() ? &cache() : nullptr; }
bool autoCheckDone() { return autoDone(); }
void setAutoCheckDone() { autoDone() = true; }

void check (std::function<void (const ReleaseInfo&)> done)
{
    juce::Thread::launch ([done] {
        juce::String err;
        const auto json = fetch (juce::URL (kApiUrl), err);
        ReleaseInfo r;
        if (json.isEmpty()) r.error = err;
        else r = parseRelease (json, platformName(), currentVersion());
        post ([done, r] {
            if (r.ok) { cache() = r; cached() = true; }
            done (r);
        });
    });
}

void install (const ReleaseInfo& info, std::function<void (bool, const juce::String&)> done)
{
    juce::Thread::launch ([done, info] {
        auto finish = [done] (bool ok, juce::String msg) { post ([done, ok, msg] { done (ok, msg); }); };
        if (info.assetUrl.isEmpty()) { finish (false, T("Pas de fichier pour cette plateforme dans la release.")); return; }

        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("BeatRackUpdate");
        tmp.createDirectory();
        const auto zip = tmp.getChildFile (info.assetName);
        juce::String err;
        if (! download (info.assetUrl, zip, err)) { finish (false, T("Échec : ") + err + "."); return; }

        // en cas d'échec, le zip est laissé dans Téléchargements pour une installation manuelle
        auto manual = [&] (const juce::String& why) {
            const auto dl = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads").getChildFile (info.assetName);
            dl.getParentDirectory().createDirectory();
            zip.copyFileTo (dl);
            dl.revealToUser();
            finish (false, why + T("\n\nLe fichier ") + info.assetName + T(" est dans Téléchargements : ferme Ableton et copie son contenu dans le dossier des plug-ins (voir README)."));
        };

        const auto dir = tmp.getChildFile ("extract");
        if (! extract (zip, dir)) { manual (T("Impossible de décompresser la mise à jour.")); return; }

        int updated = 0, failed = 0;
        for (auto& bundle : dir.findChildFiles (juce::File::findDirectories, false))
        {
            if (! (bundle.hasFileExtension ("vst3") || bundle.hasFileExtension ("component"))) continue;
            for (auto& target : targetsFor (bundle))
            {
                bool ok = replaceBundle (bundle, target);
               #if JUCE_WINDOWS
                if (! ok) ok = replaceElevated (bundle, target);
               #endif
                ok ? ++updated : ++failed;
            }
        }
        dir.deleteRecursively();

        if (updated == 0) { manual (T("Le plugin installé n'a pas pu être remplacé automatiquement.")); return; }
        juce::String msg = T("BeatRack ") + info.version + T(" est installé.\nFerme et rouvre Ableton pour l'utiliser (tes projets et presets sont conservés).");
        if (failed > 0) msg << T("\n\n(") << failed << T(" emplacement(s) n'ont pas pu être mis à jour.)");
        zip.deleteFile();
        finish (true, msg);
    });
}
} // namespace Updater
} // namespace br
