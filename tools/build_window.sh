#!/bin/bash
# Builds the PC window (package/Neo 3 Link.exe) for the .NET Framework that is part of Windows. Run from the project root in Git Bash. Needs the C# compiler of Visual Studio 2022.
set -e; export MSYS_NO_PATHCONV=1; CSC=$(ls -d "/c/Program Files/Microsoft Visual Studio/2022/"*/MSBuild/Current/Bin/Roslyn/csc.exe | head -1); N=C:/Windows/Microsoft.NET/Framework64/v4.0.30319; mkdir -p build/pc
R=""; for d in System System.Xml System.Core System.Drawing System.Windows.Forms System.Web.Extensions System.IO.Compression System.IO.Compression.FileSystem System.Xaml Microsoft.CSharp WPF/PresentationCore WPF/PresentationFramework WPF/WindowsBase; do R="$R /r:$N/$d.dll"; done
H=""; for h in src/window/hands/*.png src/window/steps/*.png; do H="$H /resource:$h,$(basename $h)"; done
I=""; [ -f src/window/app.ico ] && I=/win32icon:src/window/app.ico
"$CSC" /nologo /noconfig /nostdlib- /langversion:7.3 /target:winexe /platform:x64 /optimize+ /deterministic+ /warn:3 $R $I /win32manifest:src/window/app.manifest /resource:src/window/window.xaml,window.xaml $H "/out:build/pc/Neo 3 Link.exe" src/window/*.cs
# what waits for DisplayPort mode if "Start SteamVR" is switched on, a small program with a name of its own in Task Manager
"$CSC" /nologo /noconfig /nostdlib- /langversion:7.3 /target:winexe /platform:x64 /optimize+ /deterministic+ /warn:3 $R $I /win32manifest:src/window/app.manifest "/out:build/pc/Neo 3 Link Auto-Start.exe" src/window/headset.cs src/window/starter.cs src/window/autostart/main.cs
cp "build/pc/Neo 3 Link Auto-Start.exe" package/pc/; cp "build/pc/Neo 3 Link.exe" "package/"; echo "built package/Neo 3 Link.exe"
