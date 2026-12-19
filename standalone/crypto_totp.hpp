#pragma once

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <openssl/crypto.h>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace niceterm_cli {

inline std::string base64Encode(const std::vector<uint8_t>& data) {
    if (data.empty()) return "";
    std::string out(((data.size() + 2) / 3) * 4, '\0');
    int len = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(&out[0]),
                              data.data(),
                              static_cast<int>(data.size()));
    if (len < 0) return "";
    out.resize(static_cast<size_t>(len));
    return out;
}

inline std::vector<uint8_t> base64Decode(const std::string& b64) {
    std::string clean;
    clean.reserve(b64.size());
    for (char c : b64) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            clean.push_back(c);
        }
    }
    if (clean.empty() || clean.size() % 4 != 0) return {};
    std::vector<uint8_t> out((clean.size() / 4) * 3);
    int len = EVP_DecodeBlock(out.data(),
                              reinterpret_cast<const unsigned char*>(clean.data()),
                              static_cast<int>(clean.size()));
    if (len < 0) return {};
    size_t pad = 0;
    if (clean.size() >= 1 && clean[clean.size() - 1] == '=') ++pad;
    if (clean.size() >= 2 && clean[clean.size() - 2] == '=') ++pad;
    if (static_cast<size_t>(len) >= pad) out.resize(static_cast<size_t>(len) - pad);
    return out;
}

inline std::vector<uint8_t> defaultMachineKey() {
    std::string rawId;
    const char* paths[] = {"/etc/machine-id", "/var/lib/dbus/machine-id"};
    for (const char* p : paths) {
        std::ifstream f(p);
        if (f.is_open()) {
            std::getline(f, rawId);
            while (!rawId.empty() && (rawId.back() == '\r' || rawId.back() == '\n' || rawId.back() == ' ')) {
                rawId.pop_back();
            }
            if (!rawId.empty()) break;
        }
    }
    char host[256] = {};
    if (gethostname(host, sizeof(host)) != 0) host[0] = '\0';
    const char* home = std::getenv("HOME");
    std::string entropy = rawId + ":" + std::string(host) + ":" + (home ? std::string(home) : "") +
                          ":NiceTerm-MachineVault-Salt-v1";
    std::vector<uint8_t> hash(SHA256_DIGEST_LENGTH);
    SHA256(reinterpret_cast<const unsigned char*>(entropy.data()), entropy.size(), hash.data());
    return hash;
}

inline void secureZero(std::string& s) {
    if (!s.empty()) {
        OPENSSL_cleanse(&s[0], s.size());
        s.clear();
    }
}

inline void secureZero(std::vector<uint8_t>& v) {
    if (!v.empty()) {
        OPENSSL_cleanse(v.data(), v.size());
        v.clear();
    }
}

inline std::vector<uint8_t> deriveScryptKey(const std::string& passphrase,
                                            const std::vector<uint8_t>& salt) {
    if (passphrase.empty() || salt.size() != 16) return {};
    std::vector<uint8_t> key(32);
    const uint64_t N = 32768;
    const uint64_t r = 8;
    const uint64_t p = 1;
    const uint64_t maxmem = 64ULL * 1024ULL * 1024ULL;
    if (EVP_PBE_scrypt(passphrase.data(), passphrase.size(),
                       salt.data(), salt.size(),
                       N, r, p, maxmem,
                       key.data(), key.size()) != 1) {
        secureZero(key);
        return {};
    }
    return key;
}

inline std::vector<uint8_t> base64Decode(const std::string& b64);
inline bool decryptAes256GcmWithKey(const std::vector<uint8_t>& key,
                                    const std::vector<uint8_t>& iv,
                                    const std::vector<uint8_t>& tag,
                                    const std::vector<uint8_t>& ciphertext,
                                    std::string& outPlain) {
    if (key.size() != 32 || iv.size() != 12 || tag.size() != 16 || ciphertext.empty()) return false;
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;
    bool ok = false;
    std::vector<uint8_t> plain(ciphertext.size());
    int outlen = 0, finlen = 0;
    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(iv.size()), nullptr) == 1 &&
        EVP_DecryptInit_ex(ctx, nullptr, nullptr, key.data(), iv.data()) == 1 &&
        EVP_DecryptUpdate(ctx, plain.data(), &outlen, ciphertext.data(), static_cast<int>(ciphertext.size())) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, static_cast<int>(tag.size()),
                            const_cast<uint8_t*>(tag.data())) == 1 &&
        EVP_DecryptFinal_ex(ctx, plain.data() + outlen, &finlen) == 1) {
        plain.resize(static_cast<size_t>(outlen + finlen));
        outPlain.assign(reinterpret_cast<const char*>(plain.data()), plain.size());
        ok = true;
    }
    secureZero(plain);
    EVP_CIPHER_CTX_free(ctx);
    return ok;
}

inline std::string encryptVaultSecret(const std::string& plain, const std::string& passphrase) {
    if (plain.empty() || passphrase.empty()) return "";
    std::vector<uint8_t> salt(16), iv(12), tag(16);
    if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1 ||
        RAND_bytes(iv.data(), static_cast<int>(iv.size())) != 1) {
        return "";
    }
    auto key = deriveScryptKey(passphrase, salt);
    if (key.empty()) return "";
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) { secureZero(key); return ""; }

    std::vector<uint8_t> cipher(plain.size() + 16);
    int outlen = 0, finlen = 0;
    bool ok = (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
               EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(iv.size()), nullptr) == 1 &&
               EVP_EncryptInit_ex(ctx, nullptr, nullptr, key.data(), iv.data()) == 1 &&
               EVP_EncryptUpdate(ctx, cipher.data(), &outlen,
                                 reinterpret_cast<const unsigned char*>(plain.data()),
                                 static_cast<int>(plain.size())) == 1 &&
               EVP_EncryptFinal_ex(ctx, cipher.data() + outlen, &finlen) == 1 &&
               EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, static_cast<int>(tag.size()), tag.data()) == 1);
    EVP_CIPHER_CTX_free(ctx);
    secureZero(key);
    if (!ok) return "";
    cipher.resize(static_cast<size_t>(outlen + finlen));
    return "enc:scrypt:" + base64Encode(salt) + ":" + base64Encode(iv) + ":" +
           base64Encode(tag) + ":" + base64Encode(cipher);
}

inline bool decryptVaultSecret(const std::string& encodedCipher,
                               const std::string& passphrase,
                               std::string& outPlain) {
    outPlain.clear();
    if (passphrase.empty() || encodedCipher.rfind("enc:scrypt:", 0) != 0) return false;
    std::vector<std::string> parts;
    std::stringstream ss(encodedCipher);
    std::string item;
    while (std::getline(ss, item, ':')) parts.push_back(item);
    if (parts.size() != 6) return false;
    auto salt = base64Decode(parts[2]);
    auto iv = base64Decode(parts[3]);
    auto tag = base64Decode(parts[4]);
    auto cipher = base64Decode(parts[5]);
    auto key = deriveScryptKey(passphrase, salt);
    bool ok = decryptAes256GcmWithKey(key, iv, tag, cipher, outPlain);
    secureZero(key);
    return ok;
}

inline std::vector<uint8_t> deriveAesKey(const std::string& passphrase,
                                         const std::vector<uint8_t>& salt,
                                         int iterations = 100000) {
    std::vector<uint8_t> secret;
    if (!passphrase.empty()) {
        secret.assign(passphrase.begin(), passphrase.end());
    } else if (const char* envPass = std::getenv("NICETERM_FILE_PASSPHRASE"); envPass && envPass[0] != '\0') {
        std::string ep(envPass);
        secret.assign(ep.begin(), ep.end());
    } else {
        secret = defaultMachineKey();
    }

    std::vector<uint8_t> key(32);
    int ok = PKCS5_PBKDF2_HMAC(reinterpret_cast<const char*>(secret.data()),
                               static_cast<int>(secret.size()),
                               salt.data(),
                               static_cast<int>(salt.size()),
                               iterations,
                               EVP_sha256(),
                               static_cast<int>(key.size()),
                               key.data());
    secureZero(secret);
    if (ok != 1) {
        secureZero(key);
        return {};
    }
    return key;
}

inline bool decryptAes256Gcm(const std::vector<uint8_t>& salt,
                             const std::vector<uint8_t>& iv,
                             const std::vector<uint8_t>& tag,
                             const std::vector<uint8_t>& ciphertext,
                             const std::string& passphrase,
                             int iterations,
                             std::string& outPlain) {
    if (salt.size() != 16 || iv.size() != 12 || tag.size() != 16 || ciphertext.empty()) {
        return false;
    }
    auto key = deriveAesKey(passphrase, salt, iterations);
    if (key.empty()) return false;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;

    bool ok = false;
    std::vector<uint8_t> plain(ciphertext.size());
    int outlen = 0, finlen = 0;

    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(iv.size()), nullptr) == 1 &&
        EVP_DecryptInit_ex(ctx, nullptr, nullptr, key.data(), iv.data()) == 1 &&
        EVP_DecryptUpdate(ctx, plain.data(), &outlen, ciphertext.data(), static_cast<int>(ciphertext.size())) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, static_cast<int>(tag.size()),
                            const_cast<uint8_t*>(tag.data())) == 1 &&
        EVP_DecryptFinal_ex(ctx, plain.data() + outlen, &finlen) == 1) {
        plain.resize(static_cast<size_t>(outlen + finlen));
        outPlain.assign(reinterpret_cast<const char*>(plain.data()), plain.size());
        ok = true;
    }
    secureZero(plain);
    secureZero(key);
    EVP_CIPHER_CTX_free(ctx);
    return ok;
}

inline bool encryptAes256Gcm(const std::string& plain,
                             const std::string& passphrase,
                             std::vector<uint8_t>& outSalt,
                             std::vector<uint8_t>& outIv,
                             std::vector<uint8_t>& outTag,
                             std::vector<uint8_t>& outCiphertext,
                             int iterations = 100000) {
    outSalt.resize(16);
    outIv.resize(12);
    outTag.resize(16);
    if (RAND_bytes(outSalt.data(), 16) != 1 || RAND_bytes(outIv.data(), 12) != 1) {
        return false;
    }
    auto key = deriveAesKey(passphrase, outSalt, iterations);
    if (key.empty()) return false;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;

    bool ok = false;
    outCiphertext.resize(plain.size() + 16);
    int outlen = 0, finlen = 0;

    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(outIv.size()), nullptr) == 1 &&
        EVP_EncryptInit_ex(ctx, nullptr, nullptr, key.data(), outIv.data()) == 1 &&
        EVP_EncryptUpdate(ctx, outCiphertext.data(), &outlen,
                          reinterpret_cast<const unsigned char*>(plain.data()),
                          static_cast<int>(plain.size())) == 1 &&
        EVP_EncryptFinal_ex(ctx, outCiphertext.data() + outlen, &finlen) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, outTag.data()) == 1) {
        outCiphertext.resize(static_cast<size_t>(outlen + finlen));
        ok = true;
    }
    EVP_CIPHER_CTX_free(ctx);
    return ok;
}

inline std::string decryptEncV1String(const std::string& encoded, const std::string& passphrase) {
    if (encoded.rfind("enc:v1:", 0) != 0) return encoded;
    std::vector<std::string> parts;
    std::stringstream ss(encoded);
    std::string item;
    while (std::getline(ss, item, ':')) parts.push_back(item);
    if (parts.size() != 6) return "";

    std::string plain;
    if (decryptAes256Gcm(base64Decode(parts[2]),
                         base64Decode(parts[3]),
                         base64Decode(parts[4]),
                         base64Decode(parts[5]),
                         passphrase,
                         100000,
                         plain)) {
        return plain;
    }
    return "";
}

inline std::vector<uint8_t> base32Decode(const std::string& input) {
    std::string clean;
    for (char c : input) {
        if (!std::isspace(static_cast<unsigned char>(c)) && c != '=') {
            clean.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        }
    }
    std::vector<uint8_t> out;
    int buffer = 0;
    int bitsLeft = 0;
    for (char c : clean) {
        int val = -1;
        if (c >= 'A' && c <= 'Z') val = c - 'A';
        else if (c >= '2' && c <= '7') val = (c - '2') + 26;
        else continue;
        buffer = (buffer << 5) | val;
        bitsLeft += 5;
        if (bitsLeft >= 8) {
            out.push_back(static_cast<uint8_t>((buffer >> (bitsLeft - 8)) & 0xFF));
            bitsLeft -= 8;
        }
    }
    return out;
}

inline std::string generateTotp(const std::string& base32Secret, int64_t unixTime = -1, int period = 30, int digits = 6) {
    auto key = base32Decode(base32Secret);
    if (key.empty()) return "";
    if (unixTime < 0) unixTime = static_cast<int64_t>(std::time(nullptr));
    uint64_t counter = static_cast<uint64_t>(unixTime / period);

    uint8_t msg[8];
    for (int i = 7; i >= 0; --i) {
        msg[i] = static_cast<uint8_t>(counter & 0xFF);
        counter >>= 8;
    }

    unsigned char hmac[EVP_MAX_MD_SIZE];
    unsigned int hmacLen = 0;
    if (!HMAC(EVP_sha1(), key.data(), static_cast<int>(key.size()), msg, sizeof(msg), hmac, &hmacLen) || hmacLen < 20) {
        return "";
    }

    int offset = hmac[hmacLen - 1] & 0x0F;
    uint32_t bin = ((hmac[offset] & 0x7F) << 24) |
                   ((hmac[offset + 1] & 0xFF) << 16) |
                   ((hmac[offset + 2] & 0xFF) << 8) |
                   (hmac[offset + 3] & 0xFF);
    uint32_t mod = 1;
    for (int i = 0; i < digits; ++i) mod *= 10;
    uint32_t otp = bin % mod;

    std::ostringstream oss;
    oss << std::setw(digits) << std::setfill('0') << otp;
    return oss.str();
}

} // namespace niceterm_cli
