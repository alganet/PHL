--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_splice(): a replacement element that is a reference goes into the array as that same reference
--FILE--
<?php
/* php copies the replacement's values with their reference wrappers, so an
 * element of $replacement that is a reference is still one inside the spliced
 * array: writing either side writes both. This engine inserted the values. */
$asrThree = 3;
$asrFour = 4;
$asrIn = [0, 1, 2];
$asrRep = [&$asrThree, 'key dropped' => &$asrFour, 'plain'];
array_splice($asrIn, 1, 1, $asrRep);
var_dump($asrIn);
$asrThree = 30;
$asrIn[2] = 40;
$asrIn[3] = 'changed only here';
var_dump($asrIn[1], $asrFour, $asrRep[0]);
?>
--EXPECT--
array(5) {
  [0]=>
  int(0)
  [1]=>
  &int(3)
  [2]=>
  &int(4)
  [3]=>
  string(5) "plain"
  [4]=>
  int(2)
}
int(30)
int(40)
int(30)
