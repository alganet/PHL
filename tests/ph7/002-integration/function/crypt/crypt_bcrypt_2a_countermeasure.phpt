--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
crypt() "$2a$" applies crypt_blowfish's countermeasure for keys the old sign bug collided
--FILE--
<?php
$keys = ["\xa3", "\xff\xff\xa3", "1\xa3345", "\xff\xa334\xff\xff\xff\xa3345", "\xa3ab", "\xd1\x91", "U*U", "", str_repeat("\xaa\x55", 40)];
foreach ($keys as $k) {
    foreach (['a', 'b', 'x', 'y'] as $m) {
        echo $m, ' ', bin2hex($k), ' ', crypt($k, '$2' . $m . '$04$/OK.fbVrR/bpIqNJ5ianF.'), "\n";
    }
}
--EXPECT--
a a3 $2a$04$/OK.fbVrR/bpIqNJ5ianF.zR25Qm6CVRsvf4Bqkn0H2bcEFOKb8qq
b a3 $2b$04$/OK.fbVrR/bpIqNJ5ianF.zR25Qm6CVRsvf4Bqkn0H2bcEFOKb8qq
x a3 $2x$04$/OK.fbVrR/bpIqNJ5ianF.79F7iyfPXU.AMPgYp2WOmvgKQ4Ez/5.
y a3 $2y$04$/OK.fbVrR/bpIqNJ5ianF.zR25Qm6CVRsvf4Bqkn0H2bcEFOKb8qq
a ffffa3 $2a$04$/OK.fbVrR/bpIqNJ5ianF.Ias9ej8rVP83dbQWecz/ebYDer7Sfq6
b ffffa3 $2b$04$/OK.fbVrR/bpIqNJ5ianF.79F7iyfPXU.AMPgYp2WOmvgKQ4Ez/5.
x ffffa3 $2x$04$/OK.fbVrR/bpIqNJ5ianF.79F7iyfPXU.AMPgYp2WOmvgKQ4Ez/5.
y ffffa3 $2y$04$/OK.fbVrR/bpIqNJ5ianF.79F7iyfPXU.AMPgYp2WOmvgKQ4Ez/5.
a 31a3333435 $2a$04$/OK.fbVrR/bpIqNJ5ianF.WsR67OUV1SuqLWd.cV6AcbPBHbNlhwu
b 31a3333435 $2b$04$/OK.fbVrR/bpIqNJ5ianF.WsR67OUV1SuqLWd.cV6AcbPBHbNlhwu
x 31a3333435 $2x$04$/OK.fbVrR/bpIqNJ5ianF.PZmIKt.m7jAS2MaAgriAh2m0Mear0sG
y 31a3333435 $2y$04$/OK.fbVrR/bpIqNJ5ianF.WsR67OUV1SuqLWd.cV6AcbPBHbNlhwu
a ffa33334ffffffa3333435 $2a$04$/OK.fbVrR/bpIqNJ5ianF.PmnZifXAyP7sqefVHxdDlg.V55p1d56
b ffa33334ffffffa3333435 $2b$04$/OK.fbVrR/bpIqNJ5ianF.PZmIKt.m7jAS2MaAgriAh2m0Mear0sG
x ffa33334ffffffa3333435 $2x$04$/OK.fbVrR/bpIqNJ5ianF.PZmIKt.m7jAS2MaAgriAh2m0Mear0sG
y ffa33334ffffffa3333435 $2y$04$/OK.fbVrR/bpIqNJ5ianF.PZmIKt.m7jAS2MaAgriAh2m0Mear0sG
a a36162 $2a$04$/OK.fbVrR/bpIqNJ5ianF.af1NAliZ2sElpgHgy1DuMkfSslA5RkC
b a36162 $2b$04$/OK.fbVrR/bpIqNJ5ianF.af1NAliZ2sElpgHgy1DuMkfSslA5RkC
x a36162 $2x$04$/OK.fbVrR/bpIqNJ5ianF.af1NAliZ2sElpgHgy1DuMkfSslA5RkC
y a36162 $2y$04$/OK.fbVrR/bpIqNJ5ianF.af1NAliZ2sElpgHgy1DuMkfSslA5RkC
a d191 $2a$04$/OK.fbVrR/bpIqNJ5ianF.HpSKUfcLYHPwkh20bda1OhXVKS5mske
b d191 $2b$04$/OK.fbVrR/bpIqNJ5ianF.HpSKUfcLYHPwkh20bda1OhXVKS5mske
x d191 $2x$04$/OK.fbVrR/bpIqNJ5ianF.LvWz10VCUkohHWsEZDWjDECqU34gXyG
y d191 $2y$04$/OK.fbVrR/bpIqNJ5ianF.HpSKUfcLYHPwkh20bda1OhXVKS5mske
a 552a55 $2a$04$/OK.fbVrR/bpIqNJ5ianF.yg92IimqtRvWXY77Z3zUi.N8IwzphZO
b 552a55 $2b$04$/OK.fbVrR/bpIqNJ5ianF.yg92IimqtRvWXY77Z3zUi.N8IwzphZO
x 552a55 $2x$04$/OK.fbVrR/bpIqNJ5ianF.yg92IimqtRvWXY77Z3zUi.N8IwzphZO
y 552a55 $2y$04$/OK.fbVrR/bpIqNJ5ianF.yg92IimqtRvWXY77Z3zUi.N8IwzphZO
a  $2a$04$/OK.fbVrR/bpIqNJ5ianF.wdBKudyyroECOpLvv3jdJuqJkVNc7se
b  $2b$04$/OK.fbVrR/bpIqNJ5ianF.wdBKudyyroECOpLvv3jdJuqJkVNc7se
x  $2x$04$/OK.fbVrR/bpIqNJ5ianF.wdBKudyyroECOpLvv3jdJuqJkVNc7se
y  $2y$04$/OK.fbVrR/bpIqNJ5ianF.wdBKudyyroECOpLvv3jdJuqJkVNc7se
a aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55 $2a$04$/OK.fbVrR/bpIqNJ5ianF.ZZ6/ATnhRChgHjophELtECDTS.IBkwm
b aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55 $2b$04$/OK.fbVrR/bpIqNJ5ianF.ZZ6/ATnhRChgHjophELtECDTS.IBkwm
x aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55 $2x$04$/OK.fbVrR/bpIqNJ5ianF.FuX38yuBUB3hVJLgOsbyDpq7ujnSdRe
y aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55aa55 $2y$04$/OK.fbVrR/bpIqNJ5ianF.ZZ6/ATnhRChgHjophELtECDTS.IBkwm
