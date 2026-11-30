package com.kepyur.app

import com.kepyur.app.QuestMenuActivity.Page

// Which page the Quest's menu window shows. [running]: the radio is up; [cardButtons]: the status card asks for a button.

/** The pinch or ≡. Settings is there with no radio: the view's distance and size matter before the adapter is in. */
fun pageOnMenuAsk(running: Boolean, cardButtons: Boolean): Page =
    if (running) Page.CHANNELS else if (cardButtons) Page.CARD else Page.SETTINGS

/** Settings' Back: the page under it, or null to close the window. */
fun pageAfterSettings(running: Boolean, cardButtons: Boolean): Page? =
    if (running) Page.CHANNELS else if (cardButtons) Page.CARD else null

/** The channel list wanted by a status (the start screen) takes the window only if the user is not in Settings or Tune. */
fun panelMayTake(shown: Page?): Boolean = shown != Page.SETTINGS && shown != Page.TUNE
