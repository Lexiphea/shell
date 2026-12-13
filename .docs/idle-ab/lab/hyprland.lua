hl.monitor({output="HEADLESS-1",mode="1920x1080@60",position="2560x0",scale=1})
hl.monitor({output="",mode="2560x1440@60",position="auto",scale=1})
hl.config({misc={disable_hyprland_logo=true,disable_splash_rendering=true},animations={enabled=false},ecosystem={no_update_news=true,no_donation_nag=true}})
hl.on("hyprland.start", function () hl.exec_cmd("bash /lab/inside") end)
