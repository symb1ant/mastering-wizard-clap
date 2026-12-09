-- SPDX-License-Identifier: AGPL-3.0-or-later
on run
	set resourcesFolder to (POSIX path of (path to me)) & "Contents/Resources/"
	try
		display dialog "Remove Mastering Wizard from this Mac?" & return & return & "This deletes the CLAP plugin from ~/Library/Audio/Plug-Ins/CLAP and the standalone app from ~/Applications. Your Bitwig projects are not touched." buttons {"Cancel", "Remove"} default button "Cancel" cancel button "Cancel" with title "Mastering Wizard" with icon caution
	on error number -128
		return
	end try
	try
		set removedCount to do shell script "/bin/bash " & quoted form of (resourcesFolder & "uninstall.sh")
	on error errorMessage
		display dialog "Removing failed." & return & return & errorMessage buttons {"OK"} default button "OK" with title "Mastering Wizard" with icon stop
		return
	end try
	if removedCount is "0" then
		display dialog "Mastering Wizard wasn't installed, so there was nothing to remove." buttons {"OK"} default button "OK" with title "Mastering Wizard" with icon note
	else
		display dialog "Mastering Wizard has been removed." buttons {"OK"} default button "OK" with title "Mastering Wizard" with icon note
	end if
end run
