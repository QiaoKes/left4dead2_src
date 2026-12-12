//===== Copyright � 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
// $NoKeywords: $
//
// A growable memory class.
//===========================================================================//

#ifndef UTLFIXEDMEMORY_H
#define UTLFIXEDMEMORY_H

#ifdef _WIN32
#pragma once
#endif

#include "tier0/dbg.h"
#include "tier0/platform.h"
#include "utlmemory.h"

#include <limits.h>
#include <stdint.h>

#include "tier0/memalloc.h"
#include "tier0/memdbgon.h"

#pragma warning (disable:4100)
#pragma warning (disable:4514)

//-----------------------------------------------------------------------------

#ifdef UTLFIXEDMEMORY_TRACK
#define UTLFIXEDMEMORY_TRACK_ALLOC()		MemAlloc_RegisterAllocation( "Sum of all UtlFixedMemory", 0, NumAllocated() * sizeof(T), NumAllocated() * sizeof(T), 0 )
#define UTLFIXEDMEMORY_TRACK_FREE()		if ( !m_pMemory ) ; else MemAlloc_RegisterDeallocation( "Sum of all UtlFixedMemory", 0, NumAllocated() * sizeof(T), NumAllocated() * sizeof(T), 0 )
#else
#define UTLFIXEDMEMORY_TRACK_ALLOC()		((void)0)
#define UTLFIXEDMEMORY_TRACK_FREE()		((void)0)
#endif


//-----------------------------------------------------------------------------
// The CUtlFixedMemory class:
// A growable memory class that allocates non-sequential blocks, but is indexed sequentially
//-----------------------------------------------------------------------------
template< class T >
class CUtlFixedMemory
{
public:
	// constructor, destructor
	CUtlFixedMemory( int nGrowSize = 0, int nInitSize = 0 );
	~CUtlFixedMemory();

	// Set the size by which the memory grows
	void Init( int nGrowSize = 0, int nInitSize = 0 );

	// here to match CUtlMemory, but only used by ResetDbgInfo, so it can just return NULL
	T* Base() { return NULL; }
	const T* Base() const { return NULL; }

	class Iterator_t
	{
	public:
		explicit Iterator_t( int i ) : m_nIndex( i ) {}
		int m_nIndex;

		bool operator==( const Iterator_t &it ) const { return m_nIndex == it.m_nIndex; }
		bool operator!=( const Iterator_t &it ) const { return !( *this == it ); }
	};

	Iterator_t First() const { return Iterator_t( m_nAllocationCount ? 1 : InvalidIndex() ); }
	Iterator_t Next( const Iterator_t &it ) const
	{
		Assert( IsValidIterator( it ) );
		return IsValidIterator( it ) && it.m_nIndex < m_nAllocationCount ? Iterator_t( it.m_nIndex + 1 ) : InvalidIterator();
	}
	int GetIndex( const Iterator_t &it ) const
	{
		Assert( IsValidIterator( it ) );
		return IsValidIterator( it ) ? it.m_nIndex : InvalidIndex();
	}
	bool IsIdxAfter( int i, const Iterator_t &it ) const
	{
		Assert( IsValidIterator( it ) );
		return IsValidIterator( it ) && IsIdxValid( i ) && i > it.m_nIndex;
	}
	bool IsValidIterator( const Iterator_t &it ) const { return IsIdxValid( it.m_nIndex ); }
	Iterator_t InvalidIterator() const { return Iterator_t( InvalidIndex() ); }

	// element access
	T& operator[]( int i );
	const T& operator[]( int i ) const;
	T& Element( int i );
	const T& Element( int i ) const;

	// Can we use this index?
	bool IsIdxValid( int i ) const;

	// Specify the invalid ('null') index that we'll only return on failure
	static const int INVALID_INDEX = 0; // For use with COMPILE_TIME_ASSERT
	static int InvalidIndex() { return INVALID_INDEX; }

	// Size
	int NumAllocated() const;
	int Count() const { return NumAllocated(); }

	// Grows memory in multiples of the growth size.
	void Grow( int num = 1 );

	// Makes sure we've got at least this much memory
	void EnsureCapacity( int num );

	// Memory deallocation
	void Purge();

protected:
	// Fast swap. Indices follow their elements to the other pool.
	void Swap( CUtlFixedMemory< T > &mem );

	struct Block_t
	{
		T *m_pElements;
		int m_nFirstIndex;
	};

	const Block_t &FindBlock( int i ) const;

	// Keep element addresses stable and reserve index zero for the null handle.
	CUtlMemory< Block_t > m_Blocks;
	int m_nBlocks;
	int m_nAllocationCount;
	int m_nGrowSize;
};

//-----------------------------------------------------------------------------
// constructor, destructor
//-----------------------------------------------------------------------------

template< class T >
CUtlFixedMemory<T>::CUtlFixedMemory( int nGrowSize, int nInitAllocationCount )
: m_nBlocks( 0 ), m_nAllocationCount( 0 ), m_nGrowSize( 0 )
{
	Init( nGrowSize, nInitAllocationCount );
}

template< class T >
CUtlFixedMemory<T>::~CUtlFixedMemory()
{
	Purge();
}


//-----------------------------------------------------------------------------
// Fast swap. Indices follow their elements to the other pool.
//-----------------------------------------------------------------------------
template< class T >
void CUtlFixedMemory<T>::Swap( CUtlFixedMemory< T > &mem )
{
	m_Blocks.Swap( mem.m_Blocks );
	V_swap( m_nBlocks, mem.m_nBlocks );
	V_swap( m_nAllocationCount, mem.m_nAllocationCount );
	V_swap( m_nGrowSize, mem.m_nGrowSize );
}


//-----------------------------------------------------------------------------
// Set the size by which the memory grows - round up to the next power of 2
//-----------------------------------------------------------------------------
template< class T >
void CUtlFixedMemory<T>::Init( int nGrowSize /* = 0 */, int nInitSize /* = 0 */ )
{
	Purge();

	m_nGrowSize = nGrowSize;

	Grow( nInitSize );
}

//-----------------------------------------------------------------------------
// element access
//-----------------------------------------------------------------------------
template< class T >
inline const typename CUtlFixedMemory<T>::Block_t &CUtlFixedMemory<T>::FindBlock( int i ) const
{
	Assert( IsIdxValid( i ) );
	int first = 0;
	int last = m_nBlocks - 1;
	while ( first < last )
	{
		const int mid = first + ( last - first + 1 ) / 2;
		if ( m_Blocks[mid].m_nFirstIndex > i )
			last = mid - 1;
		else
			first = mid;
	}
	return m_Blocks[first];
}

template< class T >
inline T& CUtlFixedMemory<T>::operator[]( int i )
{
	const Block_t &block = FindBlock( i );
	return block.m_pElements[i - block.m_nFirstIndex];
}

template< class T >
inline const T& CUtlFixedMemory<T>::operator[]( int i ) const
{
	const Block_t &block = FindBlock( i );
	return block.m_pElements[i - block.m_nFirstIndex];
}

template< class T >
inline T& CUtlFixedMemory<T>::Element( int i )
{
	return ( *this )[i];
}

template< class T >
inline const T& CUtlFixedMemory<T>::Element( int i ) const
{
	return ( *this )[i];
}


//-----------------------------------------------------------------------------
// Size
//-----------------------------------------------------------------------------
template< class T >
inline int CUtlFixedMemory<T>::NumAllocated() const
{
	return m_nAllocationCount;
}


//-----------------------------------------------------------------------------
// Is element index valid?
//-----------------------------------------------------------------------------
template< class T >
inline bool CUtlFixedMemory<T>::IsIdxValid( int i ) const
{
	return i > InvalidIndex() && i <= m_nAllocationCount;
}

template< class T >
void CUtlFixedMemory<T>::Grow( int num )
{
	if ( num <= 0 )
		return;

	int nBlockSize = m_nGrowSize;
	if ( nBlockSize == 0 )
	{
		if ( m_nAllocationCount )
		{
			nBlockSize = m_nAllocationCount;
		}
		else
		{
			// Compute an allocation which is at least as big as a cache line...
			nBlockSize = ( 31 + sizeof( T ) ) / sizeof( T );
			Assert( nBlockSize );
		}
	}
	const int nGrowthUnits = ( num - 1 ) / nBlockSize + 1;
	if ( nGrowthUnits > ( INT_MAX - m_nAllocationCount ) / nBlockSize )
	{
		Error( "CUtlFixedMemory overflow!\n" );
		return;
	}
	nBlockSize *= nGrowthUnits;
	if ( static_cast< size_t >( nBlockSize ) > SIZE_MAX / sizeof( T ) )
	{
		Error( "CUtlFixedMemory overflow!\n" );
		return;
	}

	MEM_ALLOC_CREDIT_CLASS();
	T *pElements = ( T* )malloc( nBlockSize * sizeof( T ) );
	if ( !pElements )
	{
		Error( "CUtlFixedMemory overflow!\n" );
		return;
	}
	const Block_t block = { pElements, m_nAllocationCount + 1 };
	if ( m_nBlocks == m_Blocks.NumAllocated() )
		m_Blocks.Grow();
	m_Blocks[m_nBlocks++] = block;
	m_nAllocationCount += nBlockSize;
}


//-----------------------------------------------------------------------------
// Makes sure we've got at least this much memory
//-----------------------------------------------------------------------------
template< class T >
inline void CUtlFixedMemory<T>::EnsureCapacity( int num )
{
	Grow( num - NumAllocated() );
}


//-----------------------------------------------------------------------------
// Memory deallocation
//-----------------------------------------------------------------------------
template< class T >
void CUtlFixedMemory<T>::Purge()
{
	for ( int i = 0; i < m_nBlocks; ++i )
	{
		free( m_Blocks[i].m_pElements );
	}
	m_Blocks.Purge();
	m_nBlocks = 0;
	m_nAllocationCount = 0;
}

#include "tier0/memdbgoff.h"

#endif // UTLFIXEDMEMORY_H
