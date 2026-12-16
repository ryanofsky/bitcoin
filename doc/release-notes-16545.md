Configuration changes
---------------------

Error checking is stricter for the wallet `-avoidpartialspends`, `-disablewallet`, `-spendzeroconfchange`, `-walletbroadcast`, `-walletrbf`, `-keypool`, `-txconfirmtarget`, `-addresstype`, `-changetype`, `-walletnotify`, and `-wallet` settings. Values that were previously ambiguous or ignored, like `-walletbroadcast=yes`, `-nowalletbroadcast=0` or `-keypool=abc`, now cause errors on startup. Specifying one of these settings with an empty value, like `-walletbroadcast=`, now resets it to its default value instead of enabling it or setting it to 0. (#16545)

Specifying `-nowalletnotify` now disables wallet notifications instead of trying to execute the string "0" as a shell command. (#16545)
