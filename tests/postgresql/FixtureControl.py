"""Independent synthetic fixture administration/oracle using maintained libpq.

Not an application adapter. Only the external qualification harness calls this;
actual subject operations always execute through the SDK and public provider.
"""
import ctypes
import os
from pathlib import Path


class Control:
    def __init__(Self, Bundle, Profile):
        Self.Profile=Profile
        Self.Directory=os.add_dll_directory(str(Bundle.Native)) if os.name=='nt' else None
        Self.Lib=ctypes.CDLL(str(Bundle.Native/('libpq.dll' if os.name=='nt' else 'libpq.so.5')))
        Self.Lib.PQconnectdbParams.argtypes=[ctypes.POINTER(ctypes.c_char_p),ctypes.POINTER(ctypes.c_char_p),ctypes.c_int];Self.Lib.PQconnectdbParams.restype=ctypes.c_void_p
        Self.Lib.PQstatus.argtypes=[ctypes.c_void_p];Self.Lib.PQfinish.argtypes=[ctypes.c_void_p]
        Self.Lib.PQexec.argtypes=[ctypes.c_void_p,ctypes.c_char_p];Self.Lib.PQexec.restype=ctypes.c_void_p
        Self.Lib.PQresultStatus.argtypes=[ctypes.c_void_p];Self.Lib.PQclear.argtypes=[ctypes.c_void_p]
        Self.Lib.PQntuples.argtypes=[ctypes.c_void_p];Self.Lib.PQnfields.argtypes=[ctypes.c_void_p]
        Self.Lib.PQgetvalue.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.c_int];Self.Lib.PQgetvalue.restype=ctypes.c_char_p

    def SQL(Self, Text):
        Profile=Self.Profile
        Values={'hostaddr':Profile['Address'],'host':Profile['Host'],'port':str(Profile['Port']),'user':Profile['User'],'dbname':Profile['Database'],
            'password':Path(Profile['PasswordFile']).read_text().strip(),'sslmode':'disable','connect_timeout':'2','application_name':'LUIQualificationOracle'}
        Keys=(ctypes.c_char_p*(len(Values)+1))(*[K.encode() for K in Values],None)
        Bytes=(ctypes.c_char_p*(len(Values)+1))(*[V.encode() for V in Values.values()],None)
        Connection=Self.Lib.PQconnectdbParams(Keys,Bytes,0)
        assert Connection and Self.Lib.PQstatus(Connection)==0,'FixtureOracleConnectionFailed'
        try:
            Result=Self.Lib.PQexec(Connection,Text.encode())
            try:
                assert Result and Self.Lib.PQresultStatus(Result) in [1,2],'FixtureOracleStatementFailed'
                return '\n'.join('|'.join(Self.Lib.PQgetvalue(Result,R,C).decode() for C in range(Self.Lib.PQnfields(Result))) for R in range(Self.Lib.PQntuples(Result)))
            finally:
                if Result:Self.Lib.PQclear(Result)
        finally:Self.Lib.PQfinish(Connection)
