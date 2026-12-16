Configuration changes
---------------------

Error checking is stricter for the wallet `-avoidpartialspends`, `-disablewallet`, `-spendzeroconfchange`, `-walletbroadcast`, and `-walletrbf` settings. Values that were previously ambiguous or ignored, like `-walletbroadcast=yes` or `-nowalletbroadcast=0`, now cause errors on startup. Specifying one of these settings with an empty value, like `-walletbroadcast=`, now resets it to its default value instead of enabling it. (#16545)
