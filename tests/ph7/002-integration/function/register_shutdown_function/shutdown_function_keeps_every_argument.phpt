--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
register_shutdown_function() keeps every argument it is given
--FILE--
<?php
// register_shutdown_function() keeps every argument it is given -- php has no limit.
register_shutdown_function(function (...$a) { echo count($a), ': ', implode(',', $a), "\n"; },
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12);
register_shutdown_function('printf', "%s-%s-%s-%s-%s-%s-%s-%s-%s-%s-%s\n", 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k');
register_shutdown_function(function () { echo "none: ", func_num_args(), "\n"; });
register_shutdown_function(function (array $big) { echo "array of ", count($big), "\n"; }, range(1, 100));
echo "end\n";
--EXPECT--
end
12: 1,2,3,4,5,6,7,8,9,10,11,12
a-b-c-d-e-f-g-h-i-j-k
none: 0
array of 100
