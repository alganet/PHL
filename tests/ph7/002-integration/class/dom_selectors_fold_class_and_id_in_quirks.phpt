--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom selectors compare class and id without case in a quirks or limited-quirks document
--DESCRIPTION--
php sets its selector engine's quirks option for any quirks mode the HTML
parser left -- full quirks, and the limited quirks an XHTML 1.0
Transitional/Frameset or an HTML 4.01 doctype with a system identifier
gives -- and then `.class` and `#id` compare ASCII case-insensitively.
Attribute selectors stay exact, as does a no-quirks document. Limited
quirks is not quirks for the tree: a <table> still closes an open <p>.
--FILE--
<?php
$docs = [
    'quirks' => '',
    'limited (XHTML 1.0 Transitional)' => '<!DOCTYPE html PUBLIC "-//W3C//DTD XHTML 1.0 Transitional//EN">',
    'limited (HTML 4.01 Frameset + system id)' => '<!DOCTYPE html PUBLIC "-//W3C//DTD HTML 4.01 Frameset//EN" "http://www.w3.org/TR/html4/frameset.dtd">',
    'quirks (HTML 4.01 Transitional, no system id)' => '<!DOCTYPE html PUBLIC "-//W3C//DTD HTML 4.01 Transitional//EN">',
    'no quirks' => '<!doctype html>',
];
foreach ($docs as $label => $dt) {
    $d = Dom\HTMLDocument::createFromString($dt . '<div id="Main" class="Box Big"><p>x<table></table></p></div>', LIBXML_NOERROR);
    $r = [];
    foreach (['.box', '#main', '.BOX.big', ':is(.box)', 'div.box#MAIN', '[class~=box]', '[id=main]'] as $sel) {
        $r[] = "$sel=" . count($d->querySelectorAll($sel));
    }
    echo "$label: ", implode(' ', $r), "\n  ", $d->body->innerHTML, "\n";
}

--EXPECT--
quirks: .box=1 #main=1 .BOX.big=1 :is(.box)=1 div.box#MAIN=1 [class~=box]=0 [id=main]=0
  <div id="Main" class="Box Big"><p>x<table></table></p></div>
limited (XHTML 1.0 Transitional): .box=1 #main=1 .BOX.big=1 :is(.box)=1 div.box#MAIN=1 [class~=box]=0 [id=main]=0
  <div id="Main" class="Box Big"><p>x</p><table></table><p></p></div>
limited (HTML 4.01 Frameset + system id): .box=1 #main=1 .BOX.big=1 :is(.box)=1 div.box#MAIN=1 [class~=box]=0 [id=main]=0
  <div id="Main" class="Box Big"><p>x</p><table></table><p></p></div>
quirks (HTML 4.01 Transitional, no system id): .box=1 #main=1 .BOX.big=1 :is(.box)=1 div.box#MAIN=1 [class~=box]=0 [id=main]=0
  <div id="Main" class="Box Big"><p>x<table></table></p></div>
no quirks: .box=0 #main=0 .BOX.big=0 :is(.box)=0 div.box#MAIN=0 [class~=box]=0 [id=main]=0
  <div id="Main" class="Box Big"><p>x</p><table></table><p></p></div>
