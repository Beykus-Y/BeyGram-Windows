"""Source contracts complement (not replace) the hosted Windows app smoke."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class DesktopIsolationContractTest(unittest.TestCase):
    def test_install_uninstall_only_remove_tracked_resources(self):
        setup = read("Telegram/build/setup.iss")
        self.assertIn("[Files]", setup)
        self.assertNotIn("[UninstallDelete]", setup)
        self.assertNotIn("runas", setup.casefold())
        self.assertNotIn("-fixprevious", setup.casefold())
        windows = read("Telegram/SourceFiles/platform/win/specific_win.cpp")
        body = windows.split("int psFixPrevious() {", 1)[1].split("\n}", 1)[0]
        self.assertIn("return 0;", body)
        self.assertNotIn("Delete", body)
        self.assertNotIn("QFile", body)

    def test_windows_profile_validated_before_start_and_used_for_ipc(self):
        launcher = read("Telegram/SourceFiles/core/launcher.cpp")
        windows = launcher.split("#ifdef Q_OS_WIN\n\nbool HasProfileRedirect", 1)[1].split(
            "#else // Q_OS_WIN\n\nbool MoveLegacyAlphaFolder", 1
        )[0]
        self.assertIn("QIODevice::NewOnly", windows)
        opening = windows.split("bool OpenBeyGramProfile(", 1)[1]
        conflict = opening.index("HasTelegramProfileConflict(root)")
        self.assertLess(conflict, opening.index("return ownsProfile();"))
        self.assertLess(conflict, opening.index("!standardProfile && root.exists()"))
        fixture = read("beygram/build/verify-windows-profiles.ps1")
        self.assertIn("Assert-ProfileRefused ''", fixture)
        self.assertIn("Assert-ProfileRefused $portable", fixture)
        self.assertIn("Assert-FixtureWindow '' $profile", fixture)
        self.assertIn("!adoptLegacy || !RecognizedLegacyBeyGramProfile(root)", windows)
        self.assertNotIn("QDir().rename", windows)
        startup = launcher.split("int Launcher::exec()", 1)[1].split("bool Launcher::validateCustom", 1)[0]
        self.assertLess(startup.index("OpenBeyGramProfile(requested"), startup.index("Logs::start();"))
        self.assertIn("QDir::cleanPath(cWorkingDir()).toCaseFolded()", launcher)

    def test_crash_window_has_local_export_and_no_upload_transport(self):
        source = read("Telegram/SourceFiles/core/crash_report_window.cpp")
        header = read("Telegram/SourceFiles/core/crash_report_window.h")
        for remote in ("QNetwork", "QHttp", "tdesktop.com", "sendReport(", "SEND CRASH REPORT"):
            self.assertNotIn(remote, source + header)
        self.assertIn("QSaveFile(path)", source)
        self.assertIn("getSaveFileName", source)
        self.assertIn("_includeUsername.setChecked(false)", source)

    def test_cold_cache_miss_prepares_dependencies_but_invalid_restore_fails(self):
        workflow = read(".github/workflows/windows.yml")
        check = workflow.split("  prepare-check:", 1)[1].split("\n  prepare:", 1)[0]
        self.assertIn("prepare-handoff.py restore $root $zip --sha256 $env:DEPENDENCY_SHA256", check)
        self.assertIn("Could not verify or restore prepared dependencies", check)
        cold = check.split("Run the same full preparation as the DEV package", 1)[1].split(
            "Verify the Breakpad client", 1
        )[0]
        self.assertIn("if: steps.previous_cache.outputs.cache-hit != 'true'", cold)
        self.assertIn("-PrepareOnly", cold)
        self.assertIn("-WidgetHelperOnly", check)
        self.assertIn("Select dependency preparation only if its inputs changed", check)
        self.assertIn(
            "if: steps.previous_cache.outputs.cache-hit != 'true' && "
            "(steps.changed_dependencies.outputs.ota != 'true' || "
            "steps.changed_dependencies.outputs.needed != 'false')",
            cold,
        )
        self.assertIn("steps.changed_dependencies.outputs.ota != 'true' || "
            "steps.changed_dependencies.outputs.needed != 'false'",
            check.split("Compile the Windows widget helper using verified inputs", 1)[1])
        ota = workflow.split("  ota-handoff:", 1)[1]
        self.assertIn("needs.prepare-check.outputs.ota_changed == 'true'", ota)
        self.assertIn("needs.prepare-check.outputs.dependencies_changed == 'false'", ota)

    def test_widget_headroom_admission_is_early_and_cannot_replace_activation(self):
        workflow = read(".github/workflows/windows.yml")
        check = workflow.split("  prepare-check:", 1)[1].split("\n  prepare:", 1)[0]
        admission_name = "Dry-run the widget runner headroom guard before preparing dependencies"
        admission = check.split(admission_name, 1)[1].split(
            "      - name: Identify the reusable first DEV handoff", 1
        )[0]
        self.assertIn("timeout-minutes: 2", admission)
        self.assertIn("-SizeGiB 32 -OutputPath $output -DryRun", admission)
        self.assertNotIn("-IAcceptActivePagefileOnDisposableRunner", admission)
        self.assertIn("$evidence.result -cne 'dry-run'", admission)
        self.assertLess(check.index(admission_name), check.index("Run the same full preparation"))
        widget = check.split("Compile the Windows widget helper using verified inputs", 1)[1]
        self.assertIn("-SizeGiB 32 -OutputPath $output -IAcceptActivePagefileOnDisposableRunner", widget)
        self.assertNotIn("-DryRun", widget)
        self.assertLess(widget.index("$evidence.result -cne 'activated'"), widget.index("-WidgetHelperOnly"))
