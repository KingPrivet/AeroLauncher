// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2022 flowln <flowlnlnln@gmail.com>
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <QTemporaryDir>
#include <QTest>
#include "FileSystem.h"
#include "modplatform/ModIndex.h"
#include "modplatform/flame/PackManifest.h"
#include "modplatform/modrinth/InstanceUpdatePlan.h"

#include <modplatform/packwiz/Packwiz.h>

class PackwizTest : public QObject {
    Q_OBJECT

   private slots:
    // Files taken from https://github.com/packwiz/packwiz-example-pack
    void loadFromFile_Modrinth()
    {
        QString source = QFINDTESTDATA("testdata/Packwiz");

        QDir index_dir(source);
        QString slug_mod("borderless-mining");
        QString file_name = slug_mod + ".pw.toml";
        QVERIFY(index_dir.entryList().contains(file_name));

        auto metadata = Packwiz::V1::getIndexForMod(index_dir, slug_mod);

        QVERIFY(metadata.isValid());

        QCOMPARE(metadata.name, "Borderless Mining");
        QCOMPARE(metadata.filename, "borderless-mining-1.1.1+1.18.jar");
        QCOMPARE(metadata.side, ModPlatform::SideType::ClientSide);

        QCOMPARE(metadata.url, QUrl("https://cdn.modrinth.com/data/kYq5qkSL/versions/1.1.1+1.18/borderless-mining-1.1.1+1.18.jar"));
        QCOMPARE(metadata.hashFormat, "sha512");
        QCOMPARE(metadata.hash,
                 "c8fe6e15ddea32668822dddb26e1851e5f03834be4bcb2eff9c0da7fdc086a9b6cead78e31a44d3bc66335cba11144ee0337c6d5346f1ba6362306449"
                 "9b3188d");

        QCOMPARE(metadata.provider, ModPlatform::ResourceProvider::MODRINTH);
        QCOMPARE(metadata.version(), "ug2qKTPR");
        QCOMPARE(metadata.modId(), "kYq5qkSL");
    }

    void invalid_update_does_not_remove_existing_index()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir directory(temporary.path());
        const auto slug = QStringLiteral("sample");
        const auto indexPath = directory.filePath(QStringLiteral("sample.pw.toml"));
        QVERIFY(FS::write(indexPath, QByteArray("existing metadata")));
        Packwiz::V1::Mod incomplete;
        incomplete.slug = slug;
        incomplete.provider = ModPlatform::ResourceProvider::FLAME;
        incomplete.projectId = 24;
        incomplete.fileId = 0;
        QVERIFY(!Packwiz::V1::updateModIndex(directory, incomplete));
        QCOMPARE(FS::read(indexPath).value_or(QByteArray()), QByteArray("existing metadata"));
    }

    void loadFromFile_Curseforge()
    {
        QString source = QFINDTESTDATA("testdata/Packwiz");

        QDir index_dir(source);
        QString name_mod("screenshot-to-clipboard-fabric.pw.toml");
        QVERIFY(index_dir.entryList().contains(name_mod));

        // Try without the .pw.toml at the end
        name_mod.chop(8);

        auto metadata = Packwiz::V1::getIndexForMod(index_dir, name_mod);

        QVERIFY(metadata.isValid());

        QCOMPARE(metadata.name, "Screenshot to Clipboard (Fabric)");
        QCOMPARE(metadata.filename, "screenshot-to-clipboard-1.0.7-fabric.jar");
        QCOMPARE(metadata.side, ModPlatform::SideType::UniversalSide);

        QCOMPARE(metadata.url, QUrl("https://edge.forgecdn.net/files/3509/43/screenshot-to-clipboard-1.0.7-fabric.jar"));
        QCOMPARE(metadata.hashFormat, "murmur2");
        QCOMPARE(metadata.hash, "1781245820");

        QCOMPARE(metadata.provider, ModPlatform::ResourceProvider::FLAME);
        QCOMPARE(metadata.fileId, 3509043);
        QCOMPARE(metadata.projectId, 327154);
    }
    void modrinth_update_preserves_optional_state_and_move()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir game(temporary.path());
        const auto packFile = [](const QString& path, const QByteArray& contents, bool required = false) {
            return Modrinth::PackFile{ path, QCryptographicHash::Sha512,
                                       QCryptographicHash::hash(contents, QCryptographicHash::Sha512), {}, required };
        };
        QVERIFY(FS::write(game.filePath("mods/enabled.jar"), "keep"));
        QVERIFY(FS::write(game.filePath("mods/disabled.jar.disabled"), "keep disabled"));
        QVERIFY(FS::write(game.filePath("mods/renamed.jar.disabled"), "move"));
        QVERIFY(FS::write(game.filePath("mods/removed.jar"), "remove"));
        const std::vector old{ packFile("mods/enabled.jar", "keep"), packFile("mods/disabled.jar", "keep disabled"),
                               packFile("mods/renamed.jar", "move"), packFile("mods/removed.jar", "remove"),
                               packFile("mods/missing.jar", "missing") };
        const std::vector next{ packFile("mods/enabled.jar", "keep"), packFile("mods/disabled.jar", "keep disabled"),
                                packFile("mods/new-name.jar", "move"), packFile("mods/missing.jar", "missing") };
        const auto plan = Modrinth::planUpdate(game, old, next);
        QCOMPARE(plan.downloads.size(), std::size_t(2));
        QCOMPARE(plan.downloads.at(0).path, QStringLiteral("mods/new-name.jar.disabled"));
        QCOMPARE(plan.downloads.at(1).path, QStringLiteral("mods/missing.jar.disabled"));
        QVERIFY(plan.removals.contains("mods/renamed.jar.disabled"));
        QVERIFY(plan.removals.contains("mods/removed.jar"));
        QVERIFY(!plan.removals.contains("mods/enabled.jar"));
        QVERIFY(!plan.removals.contains("mods/disabled.jar.disabled"));
        QVERIFY(!plan.removals.contains("mods/disabled.jar.disabled.disabled"));

        const auto readded = Modrinth::planUpdate(game, {}, { packFile("mods/enabled.jar", "keep") });
        QVERIFY(readded.downloads.empty());
        QVERIFY(readded.removals.empty());
        const auto changed = Modrinth::planUpdate(game, old, { packFile("mods/enabled.jar", "different") });
        QCOMPARE(changed.downloads.size(), std::size_t(1));
        QCOMPARE(changed.downloads.at(0).path, QStringLiteral("mods/enabled.jar"));
    }

    void modrinth_case_only_path_update()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir game(temporary.path());
        const auto hash = QCryptographicHash::hash("same contents", QCryptographicHash::Sha512);
        const Modrinth::PackFile old{ "mods/Foo.jar", QCryptographicHash::Sha512, hash, {}, true };
        const Modrinth::PackFile next{ "mods/foo.jar", QCryptographicHash::Sha512, hash, {}, true };
        QVERIFY(FS::write(game.filePath(old.path), "same contents"));
        const auto plan = Modrinth::planUpdate(game, { old }, { next });
        if (QFileInfo::exists(game.filePath(next.path))) {
            // Same on-disk file: do not schedule its deletion under old case.
            QVERIFY(plan.downloads.empty());
            QVERIFY(plan.removals.empty());
        } else {
            QCOMPARE(plan.downloads.size(), std::size_t(1));
            QCOMPARE(plan.downloads.front().path, next.path);
            QCOMPARE(plan.removals, QStringList{ old.path });
        }
    }

    void modrinth_update_preserves_unmanaged_variants()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir game(temporary.path());
        const auto packFile = [](const QString& name, const QByteArray& contents) {
            return Modrinth::PackFile{ name, QCryptographicHash::Sha512,
                                       QCryptographicHash::hash(contents, QCryptographicHash::Sha512), {}, true };
        };
        QVERIFY(FS::write(game.filePath("mods/a.jar"), "managed"));
        QVERIFY(FS::write(game.filePath("mods/a.jar.disabled"), "user copy"));
        QVERIFY(FS::write(game.filePath("mods/b.jar.disabled"), "managed"));
        QVERIFY(FS::write(game.filePath("mods/b.jar"), "user copy"));
        QVERIFY(FS::write(game.filePath("mods/c.jar"), "user changed"));
        const std::vector old{ packFile("mods/a.jar", "managed"), packFile("mods/b.jar", "managed"), packFile("mods/c.jar", "managed") };
        const auto unchanged = Modrinth::planUpdate(game, old, { old[0], old[1] });
        QVERIFY(unchanged.downloads.empty());
        QVERIFY(unchanged.removals.empty());
        const auto changed = Modrinth::planUpdate(game, old, { packFile("mods/a.jar", "updated"), packFile("mods/b.jar", "updated") });
        QCOMPARE(changed.downloads.size(), std::size_t(2));
        QCOMPARE(changed.downloads[0].path, QStringLiteral("mods/a.jar"));
        QCOMPARE(changed.downloads[1].path, QStringLiteral("mods/b.jar.disabled"));
        QVERIFY(changed.removals.contains("mods/a.jar"));
        QVERIFY(changed.removals.contains("mods/b.jar.disabled"));
        QVERIFY(!changed.removals.contains("mods/a.jar.disabled"));
        QVERIFY(!changed.removals.contains("mods/b.jar"));
        QVERIFY(!changed.removals.contains("mods/c.jar"));
        const auto removed = Modrinth::planUpdate(game, old, {});
        QCOMPARE(removed.removals, (QStringList{ "mods/a.jar", "mods/b.jar.disabled" }));
    }

    void modrinth_distinguishes_case_sensitive_hardlinks()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir game(temporary.path());
        const auto hash = QCryptographicHash::hash("shared content", QCryptographicHash::Sha512);
        const Modrinth::PackFile old{ "mods/Foo.jar", QCryptographicHash::Sha512, hash, {}, true };
        const Modrinth::PackFile next{ "mods/foo.jar", QCryptographicHash::Sha512, hash, {}, true };
        QVERIFY(FS::write(game.filePath(old.path), "shared content"));
        if (QFileInfo::exists(game.filePath(next.path)))
            QSKIP("This filesystem has case-insensitive directory entries");
        std::error_code ec;
        std::filesystem::create_hard_link(StringUtils::toStdString(game.filePath(old.path)),
                                          StringUtils::toStdString(game.filePath(next.path)), ec);
        if (ec)
            QSKIP("This filesystem does not support hardlinks");
        const auto plan = Modrinth::planUpdate(game, { old }, { next });
        // The two names share file identity but are distinct directory
        // entries. Removing the old name must not affect the retained one.
        QVERIFY(plan.downloads.empty());
        QCOMPARE(plan.removals, QStringList{ old.path });
        QVERIFY(QFile::remove(game.filePath(plan.removals.front())));
        QCOMPARE(FS::read(game.filePath(next.path)).value_or(QByteArray()), QByteArray("shared content"));
    }

    void curseforge_installed_lookup_uses_project_id()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir game(temporary.path());
        const QDir index(game.filePath("mods/.index"));
        Packwiz::V1::Mod meta;
        meta.slug = "sample";
        meta.filename = "sample.jar";
        meta.provider = ModPlatform::ResourceProvider::FLAME;
        meta.projectId = 24;
        meta.fileId = 901;
        meta.lockUpdate = true;
        meta.hashFormat = "sha1";
        meta.hash = QString::fromLatin1(QCryptographicHash::hash("contents", QCryptographicHash::Sha1).toHex());
        QVERIFY(Packwiz::V1::updateModIndex(index, meta));
        QVERIFY(FS::write(game.filePath("mods/sample.jar.disabled"), "contents"));
        Flame::File file;
        file.projectId = 24;
        file.fileId = 901;
        file.required = false;
        QVERIFY(Flame::matchesInstalledFile(game, file));
        file.projectId = 901;  // intentionally confuse the two distinct IDs
        QVERIFY(!Flame::matchesInstalledFile(game, file));
        file.projectId = 24;
        QVERIFY(FS::write(game.filePath("mods/sample.jar.disabled"), "changed"));
        QVERIFY(!Flame::matchesInstalledFile(game, file));
    }
};

QTEST_GUILESS_MAIN(PackwizTest)

#include "Packwiz_test.moc"
