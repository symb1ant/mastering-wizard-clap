-- SPDX-License-Identifier: AGPL-3.0-or-later
on run
	set resourcesFolder to (POSIX path of (path to me)) & "Contents/Resources/"
	try
		display dialog "Install Mastering Wizard @VERSION@?" & return & return & "The CLAP plugin goes in ~/Library/Audio/Plug-Ins/CLAP and the standalone app in ~/Applications. Older copies are replaced." buttons {"Cancel", "Install"} default button "Install" cancel button "Cancel" with title "Mastering Wizard" with icon note
	on error number -128
		return
	end try
	try
		do shell script "/bin/bash " & quoted form of (resourcesFolder & "install.sh") & " " & quoted form of resourcesFolder
	on error errorMessage
		display dialog "Installation failed." & return & return & errorMessage buttons {"OK"} default button "OK" with title "Mastering Wizard" with icon stop
		return
	end try
	display dialog "Mastering Wizard @VERSION@ is installed." & return & return & "In Bitwig, rescan your plugins to find it. The standalone app is in your Applications folder." buttons {"OK"} default button "OK" with title "Mastering Wizard" with icon note
end run
