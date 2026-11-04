--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
date format "p" prints Z for the UTC, Z and GMT+0000 abbreviations only
--FILE--
<?php
/* php decides "p" on the abbreviation "T" prints, not on the offset: a
 * database zone at offset 0 under another name (Europe/London in winter is
 * "GMT") prints "+00:00". */
foreach (["UTC", "Europe/London", "Europe/Berlin", "America/Chicago", "GMT", "Etc/UTC", "Etc/GMT", "Africa/Abidjan", "Z", "+00:00", "-00:00", "+00:00:59"] as $zone) {
  try { $tz = new DateTimeZone($zone); } catch (Exception $e) { echo "$zone: bad\n"; continue; }
  foreach (["2020-03-10 22:30:41", "2020-07-10 12:00:00"] as $t) { $d = new DateTime($t, $tz); echo "$zone ", $d->format("T p P"), "\n"; }
}
foreach (["2020-03-10 22:30:41Z", "2020-03-10 22:30:41 UTC", "2020-03-10 22:30:41 GMT", "2020-03-10 22:30:41+00:00", "@0"] as $t) echo $t, ": ", date_create($t)->format("T p"), "\n";
--EXPECT--
UTC UTC Z +00:00
UTC UTC Z +00:00
Europe/London GMT +00:00 +00:00
Europe/London BST +01:00 +01:00
Europe/Berlin CET +01:00 +01:00
Europe/Berlin CEST +02:00 +02:00
America/Chicago CDT -05:00 -05:00
America/Chicago CDT -05:00 -05:00
GMT GMT +00:00 +00:00
GMT GMT +00:00 +00:00
Etc/UTC UTC Z +00:00
Etc/UTC UTC Z +00:00
Etc/GMT GMT +00:00 +00:00
Etc/GMT GMT +00:00 +00:00
Africa/Abidjan GMT +00:00 +00:00
Africa/Abidjan GMT +00:00 +00:00
Z Z Z +00:00
Z Z Z +00:00
+00:00 GMT+0000 Z +00:00
+00:00 GMT+0000 Z +00:00
-00:00 GMT+0000 Z +00:00
-00:00 GMT+0000 Z +00:00
+00:00:59 GMT+0000 Z +00:00
+00:00:59 GMT+0000 Z +00:00
2020-03-10 22:30:41Z: Z Z
2020-03-10 22:30:41 UTC: UTC Z
2020-03-10 22:30:41 GMT: GMT +00:00
2020-03-10 22:30:41+00:00: GMT+0000 Z
@0: GMT+0000 Z
