/**
 *	@brief		Implements the Cryptography interface for Linux
 *	@details	This module provides cryptographic functions.
 *	@file		Linux\Crypt.c
 *	@copyright	Copyright 2016 - 2017 Infineon Technologies AG ( www.infineon.com )
 *
 *	@copyright	All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
 *  1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
 *  2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.
 *  3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/// The used CRC-32 polynomial in hexadecimal representation
#define CRC32MASKREV 0xEDB88320

#include "Crypt.h"

#include <string.h>
#include <time.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/opensslv.h>
#include <openssl/param_build.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>

#if OPENSSL_VERSION_NUMBER < 0x30000000L
#error "OpenSSL 3.0 or later is required"
#endif

/// OAEP Pad
static const BYTE g_rgbOAEPPad[] = { 'T', 'C', 'P', 'A' };

/**
 *	@brief		Hash a buffer with the given digest
 *	@details	Uses the OpenSSL EVP digest API.
 *
 *	@param		PpMd					Digest algorithm
 *	@param		PrgbInputMessage		Input message
 *	@param		PunInputMessageSize		Input message size in bytes
 *	@param		PrgbDigest				Receives the digest
 *	@param		PunDigestSize			Expected digest size in bytes
 *	@retval		RC_SUCCESS				The operation completed successfully.
 *	@retval		RC_E_FAIL				An unexpected error occurred.
 */
_Check_return_
static unsigned int
Crypt_Digest(
	_In_								const EVP_MD*	PpMd,
	_In_bytecount_(PunInputMessageSize)	const BYTE*		PrgbInputMessage,
	_In_								unsigned int	PunInputMessageSize,
	_Out_bytecap_(PunDigestSize)		BYTE*			PrgbDigest,
	_In_								unsigned int	PunDigestSize)
{
	unsigned int unReturnValue = RC_E_FAIL;
	EVP_MD_CTX* pContext = NULL;
	unsigned int unDigestLength = 0;

	do
	{
		pContext = EVP_MD_CTX_new();
		if (NULL == pContext)
			break;

		if (1 != EVP_DigestInit_ex(pContext, PpMd, NULL))
			break;
		if (1 != EVP_DigestUpdate(pContext, PrgbInputMessage, PunInputMessageSize))
			break;
		if (1 != EVP_DigestFinal_ex(pContext, PrgbDigest, &unDigestLength))
			break;
		if (unDigestLength != PunDigestSize)
			break;

		unReturnValue = RC_SUCCESS;
	}
	WHILE_FALSE_END;

	EVP_MD_CTX_free(pContext);
	return unReturnValue;
}

/**
 *	@brief		Build an RSA public key from raw modulus and exponent bytes
 *	@details	Uses the OpenSSL 3 EVP_PKEY fromdata API.
 *
 *	@param		PrgbModulus			Public modulus buffer
 *	@param		PunModulusSize		Size of public modulus in bytes
 *	@param		PrgbExponent		Public exponent buffer
 *	@param		PunExponentSize		Size of public exponent in bytes
 *	@returns	EVP_PKEY on success, NULL on failure. Caller must EVP_PKEY_free().
 */
_Check_return_
static EVP_PKEY*
Crypt_CreateRsaPublicKey(
	_In_bytecount_(PunModulusSize)	const BYTE*		PrgbModulus,
	_In_							unsigned int	PunModulusSize,
	_In_bytecount_(PunExponentSize)	const BYTE*		PrgbExponent,
	_In_							unsigned int	PunExponentSize)
{
	EVP_PKEY* pKey = NULL;
	BIGNUM* pbnModulus = NULL;
	BIGNUM* pbnExponent = NULL;
	OSSL_PARAM_BLD* pParamBld = NULL;
	OSSL_PARAM* pParams = NULL;
	EVP_PKEY_CTX* pKeyCtx = NULL;

	do
	{
		pbnModulus = BN_bin2bn(PrgbModulus, (int)PunModulusSize, NULL);
		if (NULL == pbnModulus)
			break;

		pbnExponent = BN_bin2bn(PrgbExponent, (int)PunExponentSize, NULL);
		if (NULL == pbnExponent)
			break;

		pParamBld = OSSL_PARAM_BLD_new();
		if (NULL == pParamBld)
			break;
		if (1 != OSSL_PARAM_BLD_push_BN(pParamBld, OSSL_PKEY_PARAM_RSA_N, pbnModulus))
			break;
		if (1 != OSSL_PARAM_BLD_push_BN(pParamBld, OSSL_PKEY_PARAM_RSA_E, pbnExponent))
			break;

		pParams = OSSL_PARAM_BLD_to_param(pParamBld);
		if (NULL == pParams)
			break;

		pKeyCtx = EVP_PKEY_CTX_new_from_name(NULL, "RSA", NULL);
		if (NULL == pKeyCtx)
			break;
		if (1 != EVP_PKEY_fromdata_init(pKeyCtx))
			break;
		if (1 != EVP_PKEY_fromdata(pKeyCtx, &pKey, EVP_PKEY_PUBLIC_KEY, pParams))
		{
			EVP_PKEY_free(pKey);
			pKey = NULL;
			break;
		}
	}
	WHILE_FALSE_END;

	EVP_PKEY_CTX_free(pKeyCtx);
	OSSL_PARAM_free(pParams);
	OSSL_PARAM_BLD_free(pParamBld);
	BN_free(pbnModulus);
	BN_free(pbnExponent);

	return pKey;
}

/**
 *	@brief		Calculate HMAC-SHA-1 on the given message
 *	@details	This function calculates a HMAC-SHA-1 on the input message.
 *
 *	@param		PrgbInputMessage		Input message
 *	@param		PusInputMessageSize		Input message size in bytes
 *	@param		PrgbKey					Message authentication key
 *	@param		PrgbHMAC				Receives the HMAC
 *
 *	@retval		RC_SUCCESS				The operation completed successfully.
 *	@retval		RC_E_FAIL				An unexpected error occurred.
 *	@retval		RC_E_BAD_PARAMETER		An invalid parameter was passed to the function. PrgbInputMessage is NULL or PusInputMessageSize is 0
 */
_Check_return_
unsigned int
Crypt_HMAC(
	_In_bytecount_(PusInputMessageSize)		const BYTE*		PrgbInputMessage,
	_In_									UINT16			PusInputMessageSize,
	_In_opt_bytecount_(SHA1_DIGEST_SIZE)	const BYTE		PrgbKey[SHA1_DIGEST_SIZE],
	_Out_bytecap_(SHA1_DIGEST_SIZE)			BYTE			PrgbHMAC[SHA1_DIGEST_SIZE])
{
	unsigned int unReturnValue = RC_E_FAIL;
	EVP_MAC* pMac = NULL;
	EVP_MAC_CTX* pContext = NULL;

	do
	{
		OSSL_PARAM sParams[] = {
			OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_DIGEST, "SHA1", 0),
			OSSL_PARAM_construct_end()
		};
		size_t unHmacLength = 0;

		memset(PrgbHMAC, 0, SHA1_DIGEST_SIZE);

		// Check parameters
		if (NULL == PrgbInputMessage || 0 == PusInputMessageSize)
		{
			unReturnValue = RC_E_BAD_PARAMETER;
			break;
		}

		pMac = EVP_MAC_fetch(NULL, "HMAC", NULL);
		if (NULL == pMac)
			break;

		pContext = EVP_MAC_CTX_new(pMac);
		if (NULL == pContext)
			break;

		if (1 != EVP_MAC_init(pContext, PrgbKey, SHA1_DIGEST_SIZE, sParams))
			break;
		if (1 != EVP_MAC_update(pContext, PrgbInputMessage, PusInputMessageSize))
			break;
		if (1 != EVP_MAC_final(pContext, PrgbHMAC, &unHmacLength, SHA1_DIGEST_SIZE))
			break;
		if (unHmacLength != SHA1_DIGEST_SIZE)
			break;

		unReturnValue = RC_SUCCESS;
	}
	WHILE_FALSE_END;

	EVP_MAC_CTX_free(pContext);
	EVP_MAC_free(pMac);

	return unReturnValue;
}

/**
 *	@brief		Calculate SHA-1 on the given data
 *	@details	This function calculates a SHA-1 hash on the given data stream.
 *
 *	@param		PrgbInputMessage		Input message
 *	@param		PusInputMessageSize		Input message size in bytes
 *	@param		PrgbSHA1				Receives the SHA-1
 *
 *	@retval		RC_SUCCESS				The operation completed successfully.
 *	@retval		RC_E_FAIL				An unexpected error occurred.
 *	@retval		RC_E_BAD_PARAMETER		An invalid parameter was passed to the function. PrgbInputMessage is NULL or PusInputMessageSize is 0
 */
_Check_return_
unsigned int
Crypt_SHA1(
	_In_bytecount_(PusInputMessageSize)	const BYTE*		PrgbInputMessage,
	_In_								const UINT16	PusInputMessageSize,
	_Out_bytecap_(SHA1_DIGEST_SIZE)		BYTE			PrgbSHA1[SHA1_DIGEST_SIZE])
{
	unsigned int unReturnValue = RC_E_FAIL;
	do
	{
		memset(PrgbSHA1, 0, SHA1_DIGEST_SIZE);

		// Check parameters
		if (NULL == PrgbInputMessage || 0 == PusInputMessageSize)
		{
			unReturnValue = RC_E_BAD_PARAMETER;
			break;
		}

		unReturnValue = Crypt_Digest(EVP_sha1(), PrgbInputMessage, PusInputMessageSize, PrgbSHA1, SHA1_DIGEST_SIZE);
	}
	WHILE_FALSE_END;

	return unReturnValue;
}

/**
 *	@brief		Calculate SHA-256 on the given data
 *	@details	This function calculates a SHA-256 hash on the given data stream.
 *
 *	@param		PrgbInputMessage		Input message
 *	@param		PunInputMessageSize		Input message size in bytes
 *	@param		PrgbSHA256				Receives the SHA-256
 *
 *	@retval		RC_SUCCESS				The operation completed successfully.
 *	@retval		RC_E_FAIL				An unexpected error occurred.
 *	@retval		RC_E_BAD_PARAMETER		An invalid parameter was passed to the function. PrgbInputMessage is NULL or PunInputMessageSize is 0
 */
_Check_return_
unsigned int
Crypt_SHA256(
	_In_bytecount_(PunInputMessageSize)	const BYTE*		PrgbInputMessage,
	_In_								const UINT32	PunInputMessageSize,
	_Out_bytecap_(SHA256_DIGEST_SIZE)	BYTE			PrgbSHA256[SHA256_DIGEST_SIZE])
{
	unsigned int unReturnValue = RC_E_FAIL;

	do
	{
		memset(PrgbSHA256, 0, SHA256_DIGEST_SIZE);

		// Check parameters
		if (NULL == PrgbInputMessage || 0 == PunInputMessageSize)
		{
			unReturnValue = RC_E_BAD_PARAMETER;
			break;
		}

		unReturnValue = Crypt_Digest(EVP_sha256(), PrgbInputMessage, PunInputMessageSize, PrgbSHA256, SHA256_DIGEST_SIZE);
	}
	WHILE_FALSE_END;

	return unReturnValue;
}

/**
 *	@brief		Seed the pseudo random number generator
 *	@details	This function seeds the pseudo random number generator.
 *
 *	@param		PrgbSeed				Seed
 *	@param		PusSeedSize				Seed size in bytes
 *
 *	@retval		RC_SUCCESS				The operation completed successfully.
 *	@retval		RC_E_FAIL				An unexpected error occurred.
 *	@retval		RC_E_BAD_PARAMETER		An invalid parameter was passed to the function. PrgbSeed is NULL and PusSeedSize is not 0.
 */
_Check_return_
unsigned int
Crypt_SeedRandom(
	_In_bytecount_(PusSeedSize)	const BYTE*		PrgbSeed,
	_In_						const UINT16	PusSeedSize)
{
	unsigned int unReturnValue = RC_E_FAIL;
	do
	{
		if (NULL == PrgbSeed && 0 != PusSeedSize)
		{
			unReturnValue = RC_E_BAD_PARAMETER;
			break;
		}

		if (PrgbSeed != NULL)
		{
			RAND_seed(PrgbSeed, (UINT32)PusSeedSize);
		}
		else
		{
			// Create default seed from current time
			time_t tSeed = time(NULL);
			RAND_seed(&	tSeed, sizeof(tSeed));
		}

		if (1 != RAND_status())
		{
			unReturnValue = RC_E_FAIL;
			break;
		}
		unReturnValue = RC_SUCCESS;
	}
	WHILE_FALSE_END;
	return unReturnValue;
}

/**
 *	@brief		Get random bytes from the pseudo random number generator
 *	@details	This function gets random bytes from the pseudo random number generator.
 *
 *	@param		PusRandomSize			Number of bytes requested.
 *	@param		PrgbRandom				Receives pseudo random bytes.
 *
 *	@retval		RC_SUCCESS				The operation completed successfully.
 *	@retval		RC_E_FAIL				An unexpected error occurred.
 *	@retval		RC_E_BAD_PARAMETER		An invalid parameter was passed to the function. PrgbRandom is NULL or PusRandomSize is 0
 */
_Check_return_
unsigned int
Crypt_GetRandom(
	_In_							const UINT16	PusRandomSize,
	_Out_bytecap_(PusRandomSize)	BYTE*			PrgbRandom)
{
	unsigned int unReturnValue = RC_E_FAIL;
	do
	{
		// Check input parameters
		if (NULL == PrgbRandom || 0 == PusRandomSize)
		{
			unReturnValue = RC_E_BAD_PARAMETER;
			break;
		}

		// Initialize output data
		memset(PrgbRandom, 0, PusRandomSize);

		// Generate random data
		if (1 != RAND_bytes(PrgbRandom, (UINT32)PusRandomSize))
		{
			unReturnValue = RC_E_FAIL;
			break;
		}
		unReturnValue = RC_SUCCESS;
	}
	WHILE_FALSE_END;
	return unReturnValue;
}

/**
 *	@brief		Encrypt a byte array with a RSA 2048-bit public key
 *	@details	This function encrypts the given data stream with RSA 2048-bit.
 *
 *	@param		PusEncryptionScheme				Encryption scheme. Only CRYPT_ES_RSAESOAEP_SHA1_MGF1 is supported.
 *	@param		PunInputDataSize				Size of input data in bytes
 *	@param		PrgbInputData					Input data buffer
 *	@param		PunPublicModulusSize			Size of public modulus in bytes
 *	@param		PrgbPublicModulus				Public modulus buffer
 *	@param		PunPublicExponentSize			Size of public exponent in bytes
 *	@param		PrgbPublicExponent				Public exponent buffer
 *	@param		PpunEncryptedDataSize			In: Size of buffer for encrypted data in bytes
 *												Out: Size of encrypted data in bytes
 *	@param		PrgbEncryptedData				Encrypted data buffer
 *
 *	@retval		RC_SUCCESS				The operation completed successfully.
 *	@retval		RC_E_FAIL				An unexpected error occurred during RSA functionality.
 *	@retval		RC_E_BAD_PARAMETER		An invalid parameter was passed to the function. It was NULL or empty.
 *	@retval		RC_E_BUFFER_TOO_SMALL	In case of PrgbEncryptedData is too small
 *	@retval		RC_E_INTERNAL			In case of a not supported padding schema
 */
_Check_return_
unsigned int
Crypt_EncryptRSA(
	_In_										CRYPT_ENC_SCHEME	PusEncryptionScheme,
	_In_										unsigned int		PunInputDataSize,
	_In_bytecount_(PunInputDataSize)			const BYTE*			PrgbInputData,
	_In_										unsigned int		PunPublicModulusSize,
	_In_bytecount_(PunPublicModulusSize)		const BYTE*			PrgbPublicModulus,
	_In_										unsigned int		PunPublicExponentSize,
	_In_bytecount_(PunPublicExponentSize)		const BYTE*			PrgbPublicExponent,
	_Inout_										unsigned int*		PpunEncryptedDataSize,
	_Inout_bytecap_(*PpunEncryptedDataSize)		BYTE*				PrgbEncryptedData)
{
	unsigned int unReturnValue = RC_E_FAIL;
	EVP_PKEY* pRSAPubKey = NULL;
	EVP_PKEY_CTX* pEncryptCtx = NULL;
	BYTE* pbOaepLabel = NULL;

	do
	{
		size_t unEncryptedDataSize = 0;

		// Check input parameters
		if (NULL == PrgbInputData || 0 == PunInputDataSize ||
				NULL == PrgbPublicModulus || 0 == PunPublicModulusSize ||
				NULL == PrgbPublicExponent || 0 == PunPublicExponentSize ||
				NULL == PrgbEncryptedData || NULL == PpunEncryptedDataSize)
		{
			unReturnValue = RC_E_BAD_PARAMETER;
			break;
		}

		if (*PpunEncryptedDataSize < MAX_RSA_KEY_BYTES)
		{
			unReturnValue = RC_E_BUFFER_TOO_SMALL;
			break;
		}

		if (CRYPT_ES_RSAESOAEP_SHA1_MGF1 != PusEncryptionScheme)
		{
			unReturnValue = RC_E_INTERNAL;
			break;
		}

		pRSAPubKey = Crypt_CreateRsaPublicKey(
						 PrgbPublicModulus, PunPublicModulusSize,
						 PrgbPublicExponent, PunPublicExponentSize);
		if (NULL == pRSAPubKey)
		{
			unReturnValue = RC_E_FAIL;
			break;
		}

		pEncryptCtx = EVP_PKEY_CTX_new(pRSAPubKey, NULL);
		if (NULL == pEncryptCtx)
		{
			unReturnValue = RC_E_FAIL;
			break;
		}

		// TPM 1.2 OAEP uses SHA-1, MGF1-SHA-1, and the encoding parameter "TCPA".
		pbOaepLabel = OPENSSL_memdup(g_rgbOAEPPad, sizeof(g_rgbOAEPPad));
		if (NULL == pbOaepLabel)
		{
			unReturnValue = RC_E_FAIL;
			break;
		}

		if (1 != EVP_PKEY_encrypt_init(pEncryptCtx) ||
				1 != EVP_PKEY_CTX_set_rsa_padding(pEncryptCtx, RSA_PKCS1_OAEP_PADDING) ||
				1 != EVP_PKEY_CTX_set_rsa_oaep_md(pEncryptCtx, EVP_sha1()) ||
				1 != EVP_PKEY_CTX_set_rsa_mgf1_md(pEncryptCtx, EVP_sha1()) ||
				1 != EVP_PKEY_CTX_set0_rsa_oaep_label(pEncryptCtx, pbOaepLabel, (int)sizeof(g_rgbOAEPPad)))
		{
			unReturnValue = RC_E_FAIL;
			break;
		}
		// OpenSSL owns the label after a successful set0 call.
		pbOaepLabel = NULL;

		unEncryptedDataSize = *PpunEncryptedDataSize;
		if (1 != EVP_PKEY_encrypt(pEncryptCtx, PrgbEncryptedData, &unEncryptedDataSize, PrgbInputData, PunInputDataSize))
		{
			unReturnValue = RC_E_FAIL;
			break;
		}

		*PpunEncryptedDataSize = (unsigned int)unEncryptedDataSize;
		unReturnValue = RC_SUCCESS;
	}
	WHILE_FALSE_END;

	OPENSSL_free(pbOaepLabel);
	EVP_PKEY_CTX_free(pEncryptCtx);
	EVP_PKEY_free(pRSAPubKey);

	return unReturnValue;
}

/**
 *	@brief		Verify the given RSA PKCS#1 RSASSA-PSS signature
 *	@details	This function verifies the given RSA PKCS#1 RSASSA-PSS signature with a RSA 2048-bit public key.
 *
 *	@param		PrgbMessageHash			Message hash buffer
 *	@param		PunMessageHashSize		Size of message hash buffer
 *	@param		PrgbSignature			Signature buffer
 *	@param		PunSignatureSize		Size of the signature buffer
 *	@param		PrgbModulus				Public modulus buffer
 *	@param		PunModulusSize			Size of public modulus buffer
 *
 *	@retval		RC_SUCCESS				The operation completed successfully.
 *	@retval		RC_E_FAIL				An unexpected error occurred during RSA functionality.
 *	@retval		RC_E_BAD_PARAMETER		An invalid parameter was passed to the function. An input parameter is NULL or empty
 *	@retval		RC_E_VERIFY_SIGNATURE	In case the signature is invalid
 */
_Check_return_
unsigned int
Crypt_VerifySignature(
	_In_bytecount_(PunMessageHashSize)	const BYTE*		PrgbMessageHash,
	_In_								const UINT32	PunMessageHashSize,
	_In_bytecount_(PunSignatureSize)	const BYTE*		PrgbSignature,
	_In_								const UINT32	PunSignatureSize,
	_In_bytecount_(PunModulusSize)		const BYTE*		PrgbModulus,
	_In_								const UINT32	PunModulusSize)
{
	unsigned int unReturnValue = RC_E_FAIL;
	EVP_PKEY* pRSAPubKey = NULL;
	EVP_PKEY_CTX* pVerifyCtx = NULL;

	do
	{
		int nVerifyResult = 0;

		// Check input parameters
		if (NULL == PrgbMessageHash || 0 == PunMessageHashSize ||
				NULL == PrgbSignature || 0 == PunSignatureSize ||
				NULL == PrgbModulus || 0 == PunModulusSize)
		{
			unReturnValue = RC_E_BAD_PARAMETER;
			break;
		}

		pRSAPubKey = Crypt_CreateRsaPublicKey(
						 PrgbModulus, PunModulusSize,
						 RSA_PUB_EXPONENT_KEY_ID_0, sizeof(RSA_PUB_EXPONENT_KEY_ID_0));
		if (NULL == pRSAPubKey)
		{
			unReturnValue = RC_E_FAIL;
			break;
		}

		pVerifyCtx = EVP_PKEY_CTX_new(pRSAPubKey, NULL);
		if (NULL == pVerifyCtx)
		{
			unReturnValue = RC_E_FAIL;
			break;
		}

		if (1 != EVP_PKEY_verify_init(pVerifyCtx) ||
				1 != EVP_PKEY_CTX_set_rsa_padding(pVerifyCtx, RSA_PKCS1_PSS_PADDING) ||
				1 != EVP_PKEY_CTX_set_signature_md(pVerifyCtx, EVP_sha256()) ||
				1 != EVP_PKEY_CTX_set_rsa_mgf1_md(pVerifyCtx, EVP_sha256()) ||
				1 != EVP_PKEY_CTX_set_rsa_pss_saltlen(pVerifyCtx, CRYPT_PSS_PADDING_SALT_SIZE))
		{
			unReturnValue = RC_E_FAIL;
			break;
		}

		nVerifyResult = EVP_PKEY_verify(pVerifyCtx, PrgbSignature, PunSignatureSize, PrgbMessageHash, PunMessageHashSize);
		if (1 != nVerifyResult)
		{
			unReturnValue = (0 == nVerifyResult) ? RC_E_VERIFY_SIGNATURE : RC_E_FAIL;
			break;
		}

		unReturnValue = RC_SUCCESS;
	}
	WHILE_FALSE_END;

	EVP_PKEY_CTX_free(pVerifyCtx);
	EVP_PKEY_free(pRSAPubKey);

	return unReturnValue;
}

/**
 *	@brief		Calculate the CRC value of the given data stream
 *	@details	The function calculates bitwise a CRC over a data stream
 *
 *	@param		PpInputData			Data stream for CRC calculation
 *	@param		PnInputDataSize		Size if data to calculate the CRC
 *	@param		PpunCRC				Calculated CRC value
 *
 *	@retval		RC_SUCCESS			The operation completed successfully.
 *	@retval		RC_E_FAIL			An unexpected error occurred during CRC calculation.
 *	@retval		RC_E_BAD_PARAMETER	An invalid parameter was passed to the function. It was NULL or empty.
 */
_Check_return_
unsigned int
Crypt_CRC(
	_In_bytecount_(PnInputDataSize)	const void*		PpInputData,
	_In_							int				PnInputDataSize,
	_Inout_							unsigned int*	PpunCRC)
{
	unsigned int unReturnValue = RC_E_FAIL;

	do
	{
		unsigned int unCRC = 0;
		const unsigned char* pbInputData = (const unsigned char*)PpInputData;

		// Check parameter
		if (NULL == PpunCRC ||
				NULL == PpInputData ||
				0 == PnInputDataSize)
		{
			unReturnValue = RC_E_BAD_PARAMETER;
			break;
		}

		// Calculate CRC value
		unCRC = ~(*PpunCRC);
		while (PnInputDataSize-- != 0)
		{
			int nIndex = 0;
			unCRC ^= *pbInputData++;
			for (; nIndex < 8; nIndex++)
			{
				unCRC = (unCRC >> 1) ^ (-((int)(unCRC & 1)) & CRC32MASKREV);
			}
		}

		*PpunCRC = ~unCRC;
		unReturnValue = RC_SUCCESS;
	}
	WHILE_FALSE_END;

	return unReturnValue;
}
