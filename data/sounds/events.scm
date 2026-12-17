;; Samples are relative to sounds/ without the .wav extension.
(pingus-sounds
  (events
    (action-selected     (sample "tick") (volume 0.5))
    (action-unavailable  (sample "reject") (volume 0.35))
    (action-assigned     (silent #t))
    (action-rejected     (sample "reject") (volume 0.35))
    (history-unavailable (sample "reject") (volume 0.35))
    (route-blocked       (sample "reject") (volume 0.35))

    (metal-hit           (sample "chink"))
    (miner-strike        (sample "pick") (volume 0.32))
    (digger-drill        (sample "drill") (volume 0.15))
    (basher-strike       (sample "bash") (volume 0.14))
    (bridge-running-out  (sample "ting"))
    (armageddon-armed    (sample "tick") (volume 0.55))
    (armageddon-started  (sample "goodidea"))
    (bomber-countdown    (sample "ohno") (volume 0.5))
    (bomber-exploded     (sample "plop") (volume 0.5))
    (pingu-exited        (sample "yipee"))
    (pingu-splashed      (sample "splash") (volume 0.5))
    (guillotine-hit      (sample "splash") (volume 0.5))

    ;; No tenton.wav or thunder.wav ships with the game.
    (smasher-hit         (sample "tenton") (optional #t))
    (thunder             (sample "thunder") (optional #t))

    (menu-hover          (sample "tick"))
    (menu-confirmed      (sample "yipee"))
    (worldmap-started    (sample "letsgo"))
    (level-started       (sample "yipee"))
    (paused              (sample "plop2") (volume 0.55))
    (resumed             (sample "tick") (volume 0.55))
    (single-step         (sample "tick") (volume 0.4))
    (demo-restarted      (sample "tick") (volume 0.55))
    (demo-speed-selected (sample "tick") (volume 0.4))
    (fast-forward-start  (sample "vcr-engage") (volume 0.65))
    (fast-forward-loop   (sample "vcr-wind") (volume 0.35))
    (fast-forward-end    (sample "vcr-release") (volume 0.65))))
