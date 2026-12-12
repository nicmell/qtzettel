#pragma once

#include <QLatin1StringView>

// An SSH key of the tests, made with ssh-keygen. `publicLine` is the output
// of `ssh-keygen -y`, with the name "test".
struct TestSshKey {
  QLatin1StringView privateKey;
  QLatin1StringView passphrase;
  QLatin1StringView publicLine;
};

namespace testkeys {

inline constexpr TestSshKey ed25519OpenSsh{
    .privateKey = QLatin1StringView(R"(-----BEGIN OPENSSH PRIVATE KEY-----
b3BlbnNzaC1rZXktdjEAAAAABG5vbmUAAAAEbm9uZQAAAAAAAAABAAAAMwAAAAtzc2gtZW
QyNTUxOQAAACCJ91tqHnG0uTXWdamNopPA4Xks5Gy6XdB++LGb1Yt54QAAAIiexD5JnsQ+
SQAAAAtzc2gtZWQyNTUxOQAAACCJ91tqHnG0uTXWdamNopPA4Xks5Gy6XdB++LGb1Yt54Q
AAAECnAXJT2O5JKTjQt0JazNzOrdviHjyXCGAED8ylQT7E54n3W2oecbS5NdZ1qY2ik8Dh
eSzkbLpd0H74sZvVi3nhAAAABHRlc3QB
-----END OPENSSH PRIVATE KEY-----
)"),
    .passphrase = {},
    .publicLine = QLatin1StringView(
        "ssh-ed25519 "
        "AAAAC3NzaC1lZDI1NTE5AAAAIIn3W2oecbS5NdZ1qY2ik8DheSzkbLpd0H74sZvVi3nh "
        "test"),
};

// The seed of ed25519OpenSsh in PKCS #8, made by hand: the ssh-keygen of
// macOS 26 writes no ED25519 key in PEM.
inline constexpr TestSshKey ed25519Pem{
    .privateKey = QLatin1StringView(R"(-----BEGIN PRIVATE KEY-----
MC4CAQAwBQYDK2VwBCIEIKcBclPY7kkpONC3QlrM3M6t2+IePJcIYAQPzKVBPsTn
-----END PRIVATE KEY-----
)"),
    .passphrase = {},
    .publicLine = ed25519OpenSsh.publicLine,
};

// SEC 1 with the parameters of the curve written out, as the ssh-keygen of
// macOS 26 writes it.
inline constexpr TestSshKey ecdsaPem{
    .privateKey = QLatin1StringView(R"(-----BEGIN EC PRIVATE KEY-----
MIIBaAIBAQQg06nN8QPPz6oepW5rNZPuAhhVekuSaWRavFOzijPPhDCggfowgfcC
AQEwLAYHKoZIzj0BAQIhAP////8AAAABAAAAAAAAAAAAAAAA////////////////
MFsEIP////8AAAABAAAAAAAAAAAAAAAA///////////////8BCBaxjXYqjqT57Pr
vVV2mIa8ZR0GsMxTsPY7zjw+J9JgSwMVAMSdNgiG5wSTamZ44ROdJreBn36QBEEE
axfR8uEsQkf4vOblY6RA8ncDfYEt6zOg9KE5RdiYwpZP40Li/hp/m47n60p8D54W
K84zV2sxXs7LtkBoN79R9QIhAP////8AAAAA//////////+85vqtpxeehPO5ysL8
YyVRAgEBoUQDQgAE5/Hmc9P38hj9loeSGA7iarbn1e81CIlKilcVvDTil7k2QE4U
zGsvZ4k1XmZ34Q7k1pN08EwtDQaZ76e+Mxtyhw==
-----END EC PRIVATE KEY-----
)"),
    .passphrase = {},
    .publicLine = QLatin1StringView(
        "ecdsa-sha2-nistp256 "
        "AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBOfx5nPT9/IY/"
        "ZaHkhgO4mq259XvNQiJSopXFbw04pe5NkBOFMxrL2eJNV5md+EO5NaTdPBMLQ0Gme+"
        "nvjMbcoc= test"),
};

inline constexpr TestSshKey ecdsaPemWithPassphrase{
    .privateKey = QLatin1StringView(R"(-----BEGIN EC PRIVATE KEY-----
Proc-Type: 4,ENCRYPTED
DEK-Info: AES-128-CBC,8A1A7A78A69B2A2032C3E3BD78F8A8AC

nhKO6x7LRRNNcIGWnBoB1APoiwqq1W+9KeaLWJA82uJV3Yc+0A/OSKh6GE5JfjYG
2MgD5ltYNI8A171kT8dFfB06yqOEvxfbLc/2HVrLIE/mAjQwK33YmyHZ/dsBFqUy
QjRevTMFeAV4LOmhLyDy9DwV9mWhpYeEidV1FvWqKVziNW0L/jclv5AqaDn7wzht
ziWfGe3XK/qYN6p9Xhlki6ZSKI3N2hzim/kzp3Ar1wSGV1VfCW3hP9dPSUwH4bC0
/4R2GKm8iHRRNmhFbSMhbzSQnXpPJincW4yrc9Og7z0d6B44AK9nU+7kUjFTXS2p
u6AQk87uqEzzh/f/tamf6oY/S9zbOzGbykmrhJG7IgDLSDLjVoYuSw4Gu71qOTxb
19btZ/iZ3//MGqT4vyR7d2QzfoaQFkojbn8N7PADBXAkof2ou/NtOSvVVIPdue6x
iovN2bHFQ9gMSY5uec2q3Gc6YOiwjC2MX46G/Poz/qM=
-----END EC PRIVATE KEY-----
)"),
    .passphrase = QLatin1StringView("right passphrase"),
    .publicLine = QLatin1StringView(
        "ecdsa-sha2-nistp256 "
        "AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBGhG/"
        "Zv8HS18mswGq4rraoZebK8gnGHRhFtsYeI4p/"
        "e5vT43WhA/R/lpMmcMLoJwEfQvNEtQYcovr+And6qrtUw= test"),
};

inline constexpr TestSshKey rsaPem{
    .privateKey = QLatin1StringView(R"(-----BEGIN RSA PRIVATE KEY-----
MIIEpAIBAAKCAQEAvnFWihDVk2UogoZEaOA3mj4rN4PW95va4wescoW5/LDi7V2P
OhXmEG6PUJjAUjqFCb0TXbfR1BcMbjC+6DJCUBaIIfRLcY8YHh5NNi36zCbuV6jj
Q6dolMu69qRJkchbZHyZWveR+6sUgXIqTVyPgYajGSlTAl74vrjT+s4AmzX1yUIz
DN6hTByHqLJlWk0b6Pfm8JrdZj4Oqu8FAwEbZsopjFerKYEiQoecmRS7hFO4XvhR
xrKP7wHad0hYYDvCArVFjyWZWfMZBnsFo82T7TnbkRri246a1uWb6ZRfs5NJFYj6
qPQoJOYTloi1C5dJNcgXYu5Spn+Fr9i8EWoMPwIDAQABAoIBABybwAlLkBntR1Gc
Q+iRTikAj9NuHbvikNYsD+7AQflAxUYtGNf79Cyhvyu3VqTDn7qfyan5dC7tK3Pe
JL+S1T1ctSSMo0yy10em+6hY7eT/MCzA9SrzmhVIKZTlhxu8QmZtBUiSCj8JKzJq
6QnoDrLBe/zKpWqkw6866rUxfwvRo38V2RF2V5XgZV7zcp3sjdKukZWBS73onJoj
3gEgBV7lBcHcTCMYHGLPdvgX7n7NS4wJXc2IHSlbPr3/VG4vFlioc1pDWGT4JmIb
WwNCBvXrUQ2JDApGR6UBtUMWhE3+hDJ82/7aIsrugbZGDx94Z5QhmAnZfRGcFAUj
ocS8pIECgYEA+Vq+SW621oXySeabh3/CTF/XdCrQdiO7CfZ6+6A+g6h12l4jPRFW
X4PItCRbB9+jQPa0c9hnT8rmA15wblvcNwsz2B/vQempvx5WwlEsB5Qmjk6+io73
nkIRzyVx0ybREqL59gmISyfx+7sy5yqroJI06D6BYrzqaU58UiF5XsECgYEAw4Sp
MmsTJPkUVxoj7m8X25hNZpNFFE4Fnk+0i+Uw1TDczu++evSqmu+9RovljbY4iAO9
VNHFURva7x4YGsJqgJklUwx8jwZjUa7jxbZMuHn88J09IFUO94DZC6WWTevUl4RK
kMK65U6sXCwomcE1iDmo+GTzjptB6SYOnXc5Kv8CgYEAzsxDJAN9/0v3NPLb6fQ6
37xcoyse19uqMwkH1ceAERCVLRUFhI/sYiqZOU0tcco3SplP7wN6KuLK/+BCvkPQ
zpWr2YIimzd+X9J5gY5wRZjIoR0NSTxogAerXXBghg2bNymSxEoDjtECDxOhk7X/
wJuA5VtxUsH6ZnuA/1xjnAECgYBdFfIAQR5SQgw/FAD7agTv1ekz5vXCnwrpvoT0
/d9sAOF/3IDRxV7ceTuiNMTL3W+4wh8IHP9WiG6J3cgYJWvTYhZ1HcLHzYDHyP5E
iXCpe9rDK/mIRTbk+4FanDGdU6RZpvBhT3Tv668ACz4hRe2Yt+sMp/OVd7G/sRDQ
Q40CPQKBgQCKCAVS8vZ6xzUY3zhcHVl2ofRS1hclyZDgy5duGsgEW+SExZNqhbJq
mMvJWRk6Ty2Nv3o2cwc7yN5JsM9aaYvEtH+LV10vRK47OCrDhlgQnhX4wlBED80f
d8uCtKmnBe440z7gZhi+EelN/gqlL8F6xMGlOVM+iFNk3tEnciQpWw==
-----END RSA PRIVATE KEY-----
)"),
    .passphrase = {},
    .publicLine =
        QLatin1StringView("ssh-rsa "
                          "AAAAB3NzaC1yc2EAAAADAQABAAABAQC+"
                          "cVaKENWTZSiChkRo4DeaPis3g9b3m9rjB6xyhbn8"
                          "sOLtXY86FeYQbo9QmMBSOoUJvRNdt9HUFwxuML7oMkJQFogh9Etx"
                          "jxgeHk02LfrMJu5XqONDp"
                          "2iUy7r2pEmRyFtkfJla95H7qxSBcipNXI+BhqMZKVMCXvi+"
                          "uNP6zgCbNfXJQjMM3qFMHIeosm"
                          "VaTRvo9+bwmt1mPg6q7wUDARtmyimMV6spgSJCh5yZFLuEU7he+"
                          "FHGso/vAdp3SFhgO8ICtUW"
                          "PJZlZ8xkGewWjzZPtOduRGuLbjprW5ZvplF+"
                          "zk0kViPqo9Cgk5hOWiLULl0k1yBdi7lKmf4Wv"
                          "2LwRagw/ test"),
};

inline constexpr TestSshKey ecdsaOpenSsh{
    .privateKey = QLatin1StringView(R"(-----BEGIN OPENSSH PRIVATE KEY-----
b3BlbnNzaC1rZXktdjEAAAAABG5vbmUAAAAEbm9uZQAAAAAAAAABAAAAaAAAABNlY2RzYS
1zaGEyLW5pc3RwMjU2AAAACG5pc3RwMjU2AAAAQQQocwUwoUMuWR6gixMfvKmodUm5X1yR
zVrKGMWWUMiSQ+c4x+9XYxagNwIeu73xcOsBnD9oNlRdLBnqvGsK/iZJAAAAoHCf2p1wn9
qdAAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBChzBTChQy5ZHqCL
Ex+8qah1SblfXJHNWsoYxZZQyJJD5zjH71djFqA3Ah67vfFw6wGcP2g2VF0sGeq8awr+Jk
kAAAAhAISAXmH1hKc49lD1y7U94FrsutkrVWDRkc/oja36Wws4AAAABHRlc3QBAgM=
-----END OPENSSH PRIVATE KEY-----
)"),
    .passphrase = {},
    .publicLine = QLatin1StringView(
        "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAA"
        "BBBChzBTChQy5ZHqCLEx+8qah1SblfXJHNWsoYxZZQyJJD5zjH71djFqA3Ah67vfFw6wGc"
        "P2g2VF0sGeq8awr+Jkk= test"),
};

inline constexpr TestSshKey rsaOpenSsh{
    .privateKey = QLatin1StringView(R"(-----BEGIN OPENSSH PRIVATE KEY-----
b3BlbnNzaC1rZXktdjEAAAAABG5vbmUAAAAEbm9uZQAAAAAAAAABAAABFwAAAAdzc2gtcn
NhAAAAAwEAAQAAAQEAuD9qvlNQ586Gp0nTn7tItES7ZU4v2yWRalmmHb3+tSlPArsIkqkX
hvh7coUqO7kayGRWJtqNRYfcOu8W2C11aIR5K6Okz11ka6n6/mR2drgyy15KtDcgf7zYlc
2wB1Dyyo4bujaG8NkX7UIce0BwyO0gpLk8TFESdSrvry44cOX84R1dM1/8Ge1XptHBLIwL
kkLCtWw3yMZHp/wWcCoTG5PTWV5l3ZcC27R3ith8qT4N3ZBYx7L0uzuZ9PKCmZ4i/aulH2
kliwrZWMTzQ+tIqniaAj/kH/hA/n7VaMSMU/X5Dq8FfWKDr541hBPHlQPTKEtgXDIcNFw7
UoiIiqll3QAAA8D5CvFC+QrxQgAAAAdzc2gtcnNhAAABAQC4P2q+U1DnzoanSdOfu0i0RL
tlTi/bJZFqWaYdvf61KU8CuwiSqReG+HtyhSo7uRrIZFYm2o1Fh9w67xbYLXVohHkro6TP
XWRrqfr+ZHZ2uDLLXkq0NyB/vNiVzbAHUPLKjhu6Nobw2RftQhx7QHDI7SCkuTxMURJ1Ku
+vLjhw5fzhHV0zX/wZ7Vem0cEsjAuSQsK1bDfIxken/BZwKhMbk9NZXmXdlwLbtHeK2Hyp
Pg3dkFjHsvS7O5n08oKZniL9q6UfaSWLCtlYxPND60iqeJoCP+Qf+ED+ftVoxIxT9fkOrw
V9YoOvnjWEE8eVA9MoS2BcMhw0XDtSiIiKqWXdAAAAAwEAAQAAAQEAmzTYz6FRqyP/rFZ1
jb3vfePUVH9rstjPyV3hoHZXZPZ6V1uE2j7U0d7p5sukixDgLeTP6gT7MpJDA+Y6QTryB2
xowkkk4YXTvRpAlCG+5T0/lK9GkM9Lci97552QZmlbTSQu2UtrmuHV1Qh3A6CCIdAXSou7
7rHwsYDMza5K31Z/sQMdN+riry3OrWofqFRU6iW7TOahlLupO0hXnCHtK+AcbroGpNz5nk
iaiGpRdBibW6+aPu3nPwazvCdBUfsFAo5aJCL70wk8o8j1mJovoDk2kNysc78A5NF3cTwE
E4sUDbpd1HnFQ4/DDGTDFQUKzkibZU+oqC5TnTpcM/RVIQAAAIBE+Q8HVZCdmiiPHD1vhK
krd8SbM0ZAJjIdGR2aOXfGDjqQ+MtLzLl3bLfKLjPh5VbnlSE70UHb8IuVAPi3moXusYW3
02I6WqPBP08AB+0BmlLSsyik/fnLMbK8ZM/faCzoAcxU7t9jVqTYeQwDXZ+mAClSEYb2Fl
IDVe0lNiyg7gAAAIEA5JNLdGbSj+kEhlNWMRtNNbK+k7pqrSYV03+BXUSKbUiWYW1Pi7lR
Q5E6HH+ZacfySaBbsyCYqUxPTdT81/3DDh29fskv9Rfdge8fljAMFScK5WOPSkPBEPjFnW
m/XnpE4VsI36EyRXSo2TpUQoGKKkiP4taHqNHjRX02xFyUaHkAAACBAM5amJbVaKb+ZTL3
5XgQTK5AZpjHCKcRh1F5EcSSIPOhgZwpgbOxAV79wGeIEq73ox9l+aPwbtnq5o2YvMbBP2
tEB47LWeUVSPPEHhRKjIHDL0b/p62D0QnqYayBKHrXkTgVXoHBDdUZ6hW75nutfbaaVhxt
KcWDUS37NF6q/leFAAAABHRlc3QBAgMEBQY=
-----END OPENSSH PRIVATE KEY-----
)"),
    .passphrase = {},
    .publicLine = QLatin1StringView(
        "ssh-rsa AAAAB3NzaC1yc2EAAAADAQABAAABAQC4P2q+U1DnzoanSdOfu0i0RLtlTi/bJZ"
        "FqWaYdvf61KU8CuwiSqReG+HtyhSo7uRrIZFYm2o1Fh9w67xbYLXVohHkro6TPXWRrqfr+"
        "ZHZ2uDLLXkq0NyB/vNiVzbAHUPLKjhu6Nobw2RftQhx7QHDI7SCkuTxMURJ1Ku+vLjhw5f"
        "zhHV0zX/wZ7Vem0cEsjAuSQsK1bDfIxken/BZwKhMbk9NZXmXdlwLbtHeK2HypPg3dkFjH"
        "svS7O5n08oKZniL9q6UfaSWLCtlYxPND60iqeJoCP+Qf+ED+ftVoxIxT9fkOrwV9YoOvnj"
        "WEE8eVA9MoS2BcMhw0XDtSiIiKqWXd test"),
};

inline constexpr TestSshKey ed25519OpenSshWithPassphrase{
    .privateKey = QLatin1StringView(R"(-----BEGIN OPENSSH PRIVATE KEY-----
b3BlbnNzaC1rZXktdjEAAAAACmFlczI1Ni1jdHIAAAAGYmNyeXB0AAAAGAAAABBMWJwnT4
qH13rwv0A2Wo7bAAAAGAAAAAEAAAAzAAAAC3NzaC1lZDI1NTE5AAAAIHp8GZlhtVoc3u6s
f98YwTbLKi83Hy1HmXOt3F/OYMX3AAAAkEejG0GJLQhaXBINMzdD7HSpT63u9alJ/q5mbM
1npEulsveVaM9bV2MgKsUGDPKGg1+cABa+bc8Bqj0Hv+9v1AY6JDlBDp7ZZ0M2Zdez5SPd
7VSyKHIMI9antRST3ALkWO0UIDc93JK/Vr3t13wqNZ6rObQ8FOfT/k6NwMWaWVmrNZaMkx
qEgWe3M1lBkOIp/A==
-----END OPENSSH PRIVATE KEY-----
)"),
    .passphrase = QLatin1StringView("right passphrase"),
    .publicLine = QLatin1StringView(
        "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHp8GZlhtVoc3u6sf98YwTbLKi83Hy1HmX"
        "Ot3F/OYMX3 test"),
};

} // namespace testkeys
