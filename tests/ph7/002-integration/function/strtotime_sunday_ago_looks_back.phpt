--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A Sunday followed by ago looks back like any other weekday
--FILE--
<?php
// `ago` mirrors the weekday a relative string hunts for along with the rest of
// the vector, and Sunday -- weekday 0 -- mirrors to php's -7, so `sunday ago`
// and `N sunday ago` look BACK like every other weekday does.
date_default_timezone_set('UTC');
$base = strtotime('2010-05-27 19:18'); // a Thursday
foreach (['4 sunday ago', '4 sundays ago', '1 sunday ago', '0 sunday ago', 'sunday ago',
          'next sunday ago', '4 sunday ago 2 days', '2 monday ago', '-4 sunday',
          'sunday ago ago', '1 sunday ago ago', 'saturday ago'] as $s) {
    $t = strtotime($s, $base);
    echo str_pad($s, 22), $t === false ? 'false' : date('D Y-m-d H:i', $t), "\n";
}
$d = new DateTimeImmutable('2010-05-27 19:18', new DateTimeZone('America/Los_Angeles'));
echo $d->modify('4 sunday ago')->format('D Y-m-d H:i T'), "\n";
echo (new DateTime('2010-05-27 19:18 4 sundays ago'))->format('D Y-m-d H:i'), "\n";
--EXPECT--
4 sunday ago          Sun 2010-05-02 19:18
4 sundays ago         Sun 2010-05-02 19:18
1 sunday ago          Sun 2010-05-23 19:18
0 sunday ago          Sun 2010-05-23 19:18
sunday ago            Sun 2010-05-23 00:00
next sunday ago       Sun 2010-05-23 00:00
4 sunday ago 2 days   Tue 2010-05-04 19:18
2 monday ago          Mon 2010-05-10 19:18
-4 sunday             Sun 2010-05-02 19:18
sunday ago ago        Sun 2010-05-30 00:00
1 sunday ago ago      Sun 2010-05-30 19:18
saturday ago          Sat 2010-05-22 00:00
Sun 2010-05-02 19:18 PDT
Sun 2010-05-02 19:18
