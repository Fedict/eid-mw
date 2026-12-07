/* ****************************************************************************

* eID Middleware Project.
* Copyright (C) 2008-2009 FedICT.
*
* This is free software; you can redistribute it and/or modify it
* under the terms of the GNU Lesser General Public License version
* 3.0 as published by the Free Software Foundation.
*
* This software is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
* Lesser General Public License for more details.
*
* You should have received a copy of the GNU Lesser General Public
* License along with this software; if not, see
* http://www.gnu.org/licenses/.

**************************************************************************** */
/****************************************************************************************************/

#include "globmdrv.h"

#include "log.h"
#include "util.h"
#include "smartcard.h"

/****************************************************************************************************/

#define WHERE "BeidGetPubKey"
DWORD BeidGetPubKey(PCARD_DATA  pCardData, DWORD cbCertif, PBYTE pbCertif, DWORD *pcbPubKey, PBYTE *ppbPubKey)
{
	DWORD			dwReturn = 0;
	DWORD			dwKeyLen = 0;
	PCCERT_CONTEXT pCertContext = NULL;
	VENDOR_SPECIFIC* pVendorSpec = NULL;
	LPCSTR			lpszStructType = NULL;

	BCRYPT_ECCKEY_BLOB ECCHeader;
	BYTE bECDSA_P256[] = { 0x06,0x08,0x2A,0x86,0x48,0xCE,0x3D,0x03,0x01,0x07 }; //1.2.840.10045.3.1.7 ECDSA_P256
	BYTE bECDSA_P384[] = { 0x06,0x05,0x2B,0x81,0x04,0x00,0x22 }; //1.3.132.0.34 ECDSA_P384
	//06:		OID identifier
	//05/08:	length
	//2B:		1.3.
	//81 04:	132.
	//00:		0.
	//22:		34

#ifdef _DEBUG
	BLOBHEADER     BlobHeader;
	RSAPUBKEY      RsaPubKey;
#endif

	LogTrace(LOGTYPE_INFO, WHERE, "Enter API..");

	pCertContext = CertCreateCertificateContext(X509_ASN_ENCODING,   // The encoding type
		pbCertif,            // The encoded data from the certificate retrieved
		cbCertif);           // The length of the encoded data
	if (pCertContext == NULL)
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "CertCreateCertificateContext() returned [0x%02x]", GetLastError());
		CLEANUP(SCARD_E_UNEXPECTED);
	}

	//https://docs.microsoft.com/en-us/windows/win32/api/wincrypt/ns-wincrypt-cert_public_key_info
	pVendorSpec = pCardData->pvVendorSpecific;
	if (pVendorSpec->bBEIDCardType == BEID_ECC_CARD)
	{
		//The first byte from the subjectPublicKey indicates whether the key is compressed or uncompressed.
		//0x04 means the uncompressed form and 0x02 or 0x03 mean the compressed form
		//This byte is not wanted in the ECC key structure to be returned: 
		//				ECC key structure:

		//              BCRYPT_ECCKEY_BLOB
		//              X coord (big endian)
		//              Y coord (big endian)
		dwKeyLen = (((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).PublicKey).cbData - 1;
		LogTrace(LOGTYPE_INFO, WHERE, "PubKey length is %d + 1 compression byte", dwKeyLen);
		//LogDump((*pcbPubKey)+1, (((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).PublicKey).pbData);
		
		//Fill in the BCRYPT_ECCKEY_BLOB
		//szOID_ECC_PUBLIC_KEY: The unrestricted algorithm identifier: 1.2.840.10045.2.1
		if (strcmp(((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.pszObjId, szOID_ECC_PUBLIC_KEY) == 0)
		{
			LogTrace(LOGTYPE_INFO, WHERE, "Key algoritm %s supported ", ((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.pszObjId);
			
			if (((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.cbData == sizeof(bECDSA_P256) &&
				memcmp(((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.pbData, bECDSA_P256, sizeof(bECDSA_P256)) == 0)
			{
				ECCHeader.dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
				LogTrace(LOGTYPE_INFO, WHERE, "EC256 key algorithm supported, Algorithm.Parameters.pbData :");
				LogDump((((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.cbData), (((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.pbData));
			}
			else if (((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.cbData == sizeof(bECDSA_P384) &&
				memcmp(((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.pbData, bECDSA_P384, sizeof(bECDSA_P384)) == 0)
			{
				ECCHeader.dwMagic = BCRYPT_ECDSA_PUBLIC_P384_MAGIC;
				LogTrace(LOGTYPE_INFO, WHERE, "EC384 key algorithm supported, Algorithm.Parameters.pbData :");
				LogDump((((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.cbData), (((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.pbData));
			}
			else
			{
				LogTrace(LOGTYPE_ERROR, WHERE, "Key algorithm not supported, Algorithm.pszObjId = %s", ((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.pszObjId);
				LogTrace(LOGTYPE_ERROR, WHERE, "Key algoritm not supported, Algorithm parameter :");
				LogDump((((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.cbData), (((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.Parameters.pbData));
				CLEANUP(SCARD_E_UNEXPECTED);
			}
		}
		else
		{
			LogTrace(LOGTYPE_ERROR, WHERE, "Key algoritm %s not supported ", ((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).Algorithm.pszObjId);
			CLEANUP(SCARD_E_UNEXPECTED);
		}

		ECCHeader.cbKey = (ULONG)(dwKeyLen)/2;

		//ECC key structure :
			//
			//              BCRYPT_ECCKEY_BLOB
			//              X coord (big endian)
			//              Y coord (big endian)

		//We only support uncompressed public key points
		if (*(((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).PublicKey).pbData != 0x04)
		{
			LogTrace(LOGTYPE_ERROR, WHERE, "SubjectPublicKeyInfo did not start with 0x04");
			CLEANUP(SCARD_E_UNEXPECTED);
		}

		/* Allocate memory for the target buffer */
		*pcbPubKey = dwKeyLen + sizeof(BCRYPT_ECCKEY_BLOB);
		*ppbPubKey = pCardData->pfnCspAlloc(*pcbPubKey);
		if (*ppbPubKey == NULL)
		{
			LogTrace(LOGTYPE_ERROR, WHERE, "Error allocating memory for [*ppbPubKey]");
			CLEANUP(SCARD_E_NO_MEMORY);
		}
		
		/*copy the BCRYPT_ECCKEY_BLOB*/
		memcpy(*ppbPubKey, &ECCHeader, sizeof(BCRYPT_ECCKEY_BLOB));
		/*cat the public key (without the compression byte that precedes it)*/
		memcpy(*ppbPubKey + sizeof(BCRYPT_ECCKEY_BLOB), (((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).PublicKey).pbData + 1, dwKeyLen);

		CLEANUP(0);
	}
	else
	{

		/* Calculate the needed memory for decoding the public key info */
		if (!CryptDecodeObject(X509_ASN_ENCODING,
			RSA_CSP_PUBLICKEYBLOB,
			(((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).PublicKey).pbData,
			(((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).PublicKey).cbData,
			0,
			NULL,
			pcbPubKey))
		{
			LogTrace(LOGTYPE_ERROR, WHERE, "CryptDecodeObjectEx() returned [0x%02x]", GetLastError());
			CLEANUP(SCARD_E_UNEXPECTED);
		}
		LogTrace(LOGTYPE_INFO, WHERE, "Bytes needed to store public key: %d", *pcbPubKey);
		/* Allocate memory for the target buffer */
		*ppbPubKey = pCardData->pfnCspAlloc(*pcbPubKey);
		if (*ppbPubKey == NULL)
		{
			LogTrace(LOGTYPE_ERROR, WHERE, "Error allocating memory for [*ppbPubKey]");
			CLEANUP(SCARD_E_NO_MEMORY);
		}

		if (!CryptDecodeObject(X509_ASN_ENCODING,
			RSA_CSP_PUBLICKEYBLOB,
			(((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).PublicKey).pbData,
			(((*((*pCertContext).pCertInfo)).SubjectPublicKeyInfo).PublicKey).cbData,
			0,
			*ppbPubKey,
			pcbPubKey))
		{
			LogTrace(LOGTYPE_ERROR, WHERE, "CryptDecodeObjectEx() returned [0x%02x]", GetLastError());
			CLEANUP(SCARD_E_UNEXPECTED);
		}

		//		if (pVendorSpec->bBEIDCardType == BEID_RSA_CARD)
				/* The ALG_ID should be CALG_RSA_SIGN (0x00002400) */
		(*ppbPubKey)[5] = 0x24;


#ifdef _DEBUG
		/*
		* The data in memory is stored in little endian (the least significant byte (LSB) goes first),
		* so the modulus and all other variables in the structure will follow that format.
		* http://msdn2.microsoft.com/en-us/library/aa387453(VS.85).aspx (BLOBHEADER)
		* http://msdn2.microsoft.com/en-us/library/aa387685(VS.85).aspx (RSAPUBKEY)
		*
		*/

		memcpy(&BlobHeader, *ppbPubKey, sizeof(BLOBHEADER));
		memcpy(&RsaPubKey, *ppbPubKey + sizeof(BLOBHEADER), sizeof(RSAPUBKEY));
#endif
	}
cleanup:

	if (pCertContext != NULL)
	{
		CertFreeCertificateContext(pCertContext);
		pCertContext = NULL;
	}

	return (dwReturn);
	}
#undef WHERE

/****************************************************************************************************/

static BOOL BeidIsApprovedRootCA(PCCERT_CONTEXT pCertContext)
{
	/* SHA-256 fingerprints of the DER SubjectPublicKeyInfo values. */
	static const BYTE pbRootCAHashes[][32] = {
		/* belgiumrca4.pem and belgiumrca4b.pem share this key. */
		{ 0xb1, 0x53, 0x8a, 0x90, 0x71, 0x70, 0x5a, 0x92, 0xd9, 0x38, 0xe5, 0x06, 0xb7, 0x38, 0xda, 0x0c,
		  0xaf, 0xd1, 0xae, 0x66, 0xae, 0xc2, 0xee, 0xdd, 0xc7, 0x54, 0x79, 0xd4, 0x33, 0xbd, 0x87, 0x76 },
		/* belgiumrca6.pem */
		{ 0x89, 0x4a, 0xd2, 0x23, 0x2f, 0xe6, 0x9b, 0xb0, 0x9e, 0x83, 0x70, 0xef, 0x38, 0x7e, 0xc1, 0xc6,
		  0x6a, 0xb6, 0xa4, 0xce, 0x53, 0xc8, 0x11, 0xfd, 0x3c, 0x8c, 0xed, 0x5b, 0x51, 0x58, 0xd8, 0xc1 }
	};
	PCERT_INFO pCertInfo = pCertContext->pCertInfo;
	BYTE pbHash[sizeof(pbRootCAHashes[0])];
	DWORD cbHash = sizeof(pbHash);
	size_t i;

	if (!CryptHashPublicKeyInfo(0, CALG_SHA_256, 0, X509_ASN_ENCODING,
			&pCertInfo->SubjectPublicKeyInfo, pbHash, &cbHash) || cbHash != sizeof(pbHash))
	{
		return FALSE;
	}
	for (i = 0; i < ARRAYSIZE(pbRootCAHashes); i++)
	{
		if (memcmp(pbHash, pbRootCAHashes[i], sizeof(pbHash)) == 0)
		{
			return TRUE;
		}
	}
	return FALSE;
}

static BOOL BeidIsIntermediateCA(PCCERT_CONTEXT pCertContext, PCCERT_CONTEXT pRootCertContext)
{
	PCERT_INFO pCertInfo = pCertContext->pCertInfo;
	PCERT_EXTENSION pConstraints = CertFindExtension(szOID_BASIC_CONSTRAINTS2,
		pCertInfo->cExtension, pCertInfo->rgExtension);
	CERT_BASIC_CONSTRAINTS2_INFO constraints;
	DWORD cbConstraints = sizeof(constraints);

	/* Only export a subordinate CA signed by a separate issuer key. */
	return pConstraints != NULL &&
		CryptDecodeObjectEx(X509_ASN_ENCODING, X509_BASIC_CONSTRAINTS2,
			pConstraints->Value.pbData, pConstraints->Value.cbData, 0, NULL, &constraints, &cbConstraints) &&
		constraints.fCA &&
		CertCompareCertificateName(X509_ASN_ENCODING, &pCertInfo->Issuer, &pRootCertContext->pCertInfo->Subject) &&
		!CertCompareCertificateName(X509_ASN_ENCODING, &pCertInfo->Issuer, &pCertInfo->Subject) &&
		CryptVerifyCertificateSignatureEx(0, X509_ASN_ENCODING,
			CRYPT_VERIFY_CERT_SIGN_SUBJECT_CERT, (void *)pCertContext,
			CRYPT_VERIFY_CERT_SIGN_ISSUER_CERT, (void *)pRootCertContext, 0, NULL) &&
		!CryptVerifyCertificateSignatureEx(0, X509_ASN_ENCODING,
			CRYPT_VERIFY_CERT_SIGN_SUBJECT_CERT, (void *)pCertContext,
			CRYPT_VERIFY_CERT_SIGN_ISSUER_PUBKEY, &pCertInfo->SubjectPublicKeyInfo, 0, NULL);
}

#define WHERE "BeidCreateMSRoots"
DWORD BeidCreateMSRoots(PCARD_DATA  pCardData, DWORD *pcbMSRoots, PBYTE *ppbMSRoots)
{
	DWORD          dwReturn = 0;

	DWORD          cbCertif = 0;
	PBYTE          pbCertif = NULL;

	HCERTSTORE     hMemoryStore = NULL;         // A memory store handle
	PCCERT_CONTEXT pCertContext = NULL;
	PCCERT_CONTEXT pRootCertContext = NULL;
	CERT_BLOB      blob = { 0, NULL };
	BOOL           fApprovedRootCA;

	dwReturn = BeidReadCert(pCardData, CERT_CA, &cbCertif, &pbCertif);
	if (dwReturn != SCARD_S_SUCCESS || pbCertif == NULL || cbCertif == 0)
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "BeidReadCert[CERT_CA] returned [%d]", dwReturn);
		CLEANUP(SCARD_E_UNEXPECTED);
	}

#ifdef _DEBUG
	LogDumpBin("C:\\SmartCardMinidriverTest\\certca.crt", cbCertif, (char *)pbCertif);
#endif

	//-------------------------------------------------------------------
	//  Open a memory certificate store. After the store is open,
	//  certificates can be added to it.
	hMemoryStore = CertOpenStore(CERT_STORE_PROV_MEMORY,    // A memory store
		0,                         // Encoding type 
		// Not used with a memory store
		(HCRYPTPROV)NULL,          // Use the default provider
		0,                         // No flags
		NULL);                     // Not needed
	if (hMemoryStore == NULL)
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "CertOpenStore returned [0x%x]", GetLastError());
		CLEANUP(SCARD_E_UNEXPECTED);
	}

	pCertContext = CertCreateCertificateContext(X509_ASN_ENCODING,   // The encoding type
		pbCertif,            // The encoded data from the certificate retrieved
		cbCertif);           // The length of the encoded data
	if (pCertContext == NULL)
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "CertCreateCertificateContext() returned [0x%x]", GetLastError());
		CLEANUP(SCARD_E_UNEXPECTED);
	}
	if (pbCertif != NULL)
	{
		pCardData->pfnCspFree(pbCertif);
		pbCertif = NULL;
	}
	cbCertif = 0;

	dwReturn = BeidReadCert(pCardData, CERT_ROOTCA, &cbCertif, &pbCertif);
	if (dwReturn != SCARD_S_SUCCESS)
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "BeidReadCert[CERT_ROOTCA] returned [%d]", dwReturn);
		CLEANUP(SCARD_E_UNEXPECTED);
	}
	if (pbCertif != NULL && cbCertif != 0)
	{
		pRootCertContext = CertCreateCertificateContext(X509_ASN_ENCODING, pbCertif, cbCertif);
	}
	/* Use the card's self-signed root to verify the intermediate, even when the root is withheld. */
	if (pRootCertContext == NULL ||
		!CertCompareCertificateName(X509_ASN_ENCODING, &pRootCertContext->pCertInfo->Subject,
			&pRootCertContext->pCertInfo->Issuer) ||
		!CryptVerifyCertificateSignatureEx(0, X509_ASN_ENCODING,
			CRYPT_VERIFY_CERT_SIGN_SUBJECT_CERT, (void *)pRootCertContext,
			CRYPT_VERIFY_CERT_SIGN_ISSUER_PUBKEY, &pRootCertContext->pCertInfo->SubjectPublicKeyInfo, 0, NULL))
	{
		LogTrace(LOGTYPE_INFO, WHERE, "Skipping certificate propagation for an unverified root CA");
		goto save;
	}
	fApprovedRootCA = BeidIsApprovedRootCA(pRootCertContext);
#ifdef _DEBUG
	if (fApprovedRootCA)
	{
		LogDumpBin("C:\\SmartCardMinidriverTest\\certroot.crt", cbCertif, (char *)pbCertif);
	}
#endif

	if (!BeidIsIntermediateCA(pCertContext, pRootCertContext))
	{
		LogTrace(LOGTYPE_INFO, WHERE, "Skipping certificate propagation for an unverified intermediate CA");
		goto save;
	}

	if (!CertAddCertificateContextToStore(hMemoryStore, pCertContext, CERT_STORE_ADD_REPLACE_EXISTING, NULL) ||
		(fApprovedRootCA && !CertAddCertificateContextToStore(hMemoryStore,
			pRootCertContext, CERT_STORE_ADD_REPLACE_EXISTING, NULL)))
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "CertAddCertificateContextToStore() returned [0x%x]", GetLastError());
		CLEANUP(SCARD_E_UNEXPECTED);
	}
	if (!fApprovedRootCA)
	{
		LogTrace(LOGTYPE_INFO, WHERE, "Propagating the intermediate CA only because the root CA is unapproved");
	}

save:
	/* Keep the virtual msroots file readable even when its certificate store is empty. */
	if (CertSaveStore(hMemoryStore,
		X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
		CERT_STORE_SAVE_AS_PKCS7,
		CERT_STORE_SAVE_TO_MEMORY,
		&blob,
		0) == FALSE)
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "CertSaveStore() returned [0x%x]", GetLastError());
		CLEANUP(SCARD_E_UNEXPECTED);
	}
	/* Use the encoded length for both file info and reads. */
	blob.pbData = pCardData->pfnCspAlloc(blob.cbData);
	if (blob.pbData == NULL)
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "Error allocating memory for msroots");
		CLEANUP(SCARD_E_NO_MEMORY);
	}

	if (CertSaveStore(hMemoryStore,
		X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
		CERT_STORE_SAVE_AS_PKCS7,
		CERT_STORE_SAVE_TO_MEMORY,
		&blob,
		0) == FALSE)
	{
		LogTrace(LOGTYPE_ERROR, WHERE, "CertSaveStore() returned [0x%x]", GetLastError());
		CLEANUP(SCARD_E_UNEXPECTED);
	}
	*pcbMSRoots = blob.cbData;
	if (ppbMSRoots != NULL)
	{
		*ppbMSRoots = blob.pbData;
		blob.pbData = NULL;
	}

cleanup:
	if (blob.pbData != NULL)
	{
		pCardData->pfnCspFree(blob.pbData);
	}
	if (pCertContext != NULL)
	{
		CertFreeCertificateContext(pCertContext);
		pCertContext = NULL;
	}
	if (pRootCertContext != NULL)
	{
		CertFreeCertificateContext(pRootCertContext);
	}
	if (pbCertif != NULL)
	{
		pCardData->pfnCspFree(pbCertif);
		pbCertif = NULL;
	}
	if (hMemoryStore != NULL)
	{
		CertCloseStore(hMemoryStore, CERT_CLOSE_STORE_FORCE_FLAG);
	}

	return (dwReturn);
}

