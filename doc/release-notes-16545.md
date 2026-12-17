Configuration changes
---------------------

Error checking is stricter for the wallet `-avoidpartialspends`, `-disablewallet`, `-spendzeroconfchange`, `-walletbroadcast`, `-walletrbf`, `-keypool`, `-txconfirmtarget`, `-addresstype`, `-changetype`, `-walletnotify`, and `-wallet` settings. Values that were previously ambiguous or ignored, like `-walletbroadcast=yes`, `-nowalletbroadcast=0` or `-keypool=abc`, now cause errors on startup. Specifying one of these settings with an empty value, like `-walletbroadcast=`, now resets it to its default value instead of enabling it or setting it to 0. (#16545)

Specifying `-nowalletnotify` now disables wallet notifications instead of trying to execute the string "0" as a shell command. (#16545)

Error checking is also stricter for the `-listen`, `-server` and `-natpmp` settings, which the GUI stores in the `settings.json` file. Values other than 0 and 1, like `-listen=yes`, now cause errors on startup instead of being treated as 0, and a value in `settings.json` that is not a boolean is reported when the file is read. (#16545)

Error checking is stricter for the `-dbcache`, `-par` and `-prune` settings. Values that are not integers, like `-dbcache=abc`, `-par=2x` or `-prune` without a value, now cause errors on startup instead of being treated as 0. `-nodbcache` and `-nopar` are errors too: they used to select the minimum cache size and the automatic number of threads, which is not what disabling a setting suggests. Use `-dbcache=<n>` and `-par=0` instead. (#16545)

Specifying `-nosigner` now means no external signer, instead of trying to run a command named "0". `-signer` and the GUI `-lang` setting can no longer be specified without a value. (#16545)

The `-mempoolexpiry`, `-limitclustercount`, `-limitclustersize`, `-limitancestorcount`, `-limitdescendantcount`, `-datacarriersize` and `-bytespersigop` settings now reject values that are not integers or are outside an accepted range, like `-limitclustercount=0` or `-mempoolexpiry=100000`, with an error on startup. The ranges are 0 to 8760 hours (one year) for `-mempoolexpiry`, 1 to 64 for `-limitclustercount`, 1 to 1000 kilobytes (the size of a block) for `-limitclustersize`, 0 to 1000 for `-limitancestorcount` and `-limitdescendantcount`, 0 to 1000000 bytes for `-datacarriersize`, and 0 to 100000 for `-bytespersigop`. Negating any of these settings except `-bytespersigop` is an error, because it would set a limit to 0. (#16545)

The `-maxsendbuffer`, `-maxreceivebuffer`, `-bantime` and `-timeout` settings also reject values that are not integers or are outside an accepted range: 0 to 1000000 kilobytes per connection for the send and receive buffers, 1 second to ten years for `-bantime`, and 1 to 3600000 milliseconds (one hour) for `-timeout`. `-timeout=0` and negative values used to be replaced by the default silently, and `-bantime=0` created bans that had already expired. Negating these settings is an error. (#16545)

The debug settings `-maxtipage` and `-dbbatchsize` reject values outside 0 to ten years and 0 to 1 GiB, and `-dbcrashratio` rejects negative values. (#16545)
