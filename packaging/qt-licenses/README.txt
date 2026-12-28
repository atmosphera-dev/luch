Qt libraries in Luch
====================

Luch comes with shared libraries of the Qt framework, Copyright (C) The Qt
Company Ltd. and other contributors. Luch uses Qt under the GNU Lesser General
Public License, version 3 (LGPL-3.0-only.txt, which builds on
GPL-3.0-only.txt).

The .spdx files in this directory are Qt's own records for the bundled Qt
version. They list its parts, including third-party code, with copyright notices
and licenses. The license texts they name are the .txt files next to them, or
are inside the .spdx files.

Source code of each Qt version:
https://download.qt.io/official_releases/qt/

The libraries are separate files and can be replaced with your own compatible
builds. On Windows they are beside luch.exe and in the folders there. On macOS
they are under Contents/Frameworks and Contents/PlugIns of Luch.app; sign the app
again afterwards:

    codesign --force --deep --sign - Luch.app
