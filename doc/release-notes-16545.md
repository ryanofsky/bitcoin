Configuration changes
---------------------

Error checking is stricter for the wallet `-avoidpartialspends`, `-disablewallet`, `-spendzeroconfchange`, `-walletbroadcast`, `-walletrbf`, `-keypool`, `-txconfirmtarget`, `-addresstype`, `-changetype`, `-walletnotify`, and `-wallet` settings. Values that were previously ambiguous or ignored, like `-walletbroadcast=yes`, `-nowalletbroadcast=0` or `-keypool=abc`, now cause errors on startup. Specifying one of these settings with an empty value, like `-walletbroadcast=`, now resets it to its default value instead of enabling it or setting it to 0. (#16545)

Specifying `-nowalletnotify` now disables wallet notifications instead of trying to execute the string "0" as a shell command. (#16545)

Error checking is also stricter for the `-listen`, `-server` and `-natpmp` settings, which the GUI stores in the `settings.json` file. Values other than 0 and 1, like `-listen=yes`, now cause errors on startup instead of being treated as 0, and a value in `settings.json` that is not a boolean is reported when the file is read. (#16545)

Error checking is stricter for the `-dbcache`, `-par` and `-prune` settings. Values that are not integers, like `-dbcache=abc`, `-par=2x` or `-prune` without a value, now cause errors on startup instead of being treated as 0. `-nodbcache` and `-nopar` are errors too: they used to select the minimum cache size and the automatic number of threads, which is not what disabling a setting suggests. Use `-dbcache=<n>` and `-par=0` instead. (#16545)

Specifying `-nosigner` now means no external signer, instead of trying to run a command named "0". `-signer` and the GUI `-lang` setting can no longer be specified without a value. (#16545)
